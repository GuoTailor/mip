/*
 * Copyright © 2020 Google, Inc.
 * SPDX-License-Identifier: MIT
 */

#include "nir_serialize.h"

#include "ir3_compiler.h"
#include "ir3_nir.h"

#define debug 0

/*
 * Shader disk-cache implementation.
 *
 * Note that at least in the EGL_ANDROID_blob_cache, we should never
 * rely on inter-dependencies between different cache entries:
 *
 *    No guarantees are made as to whether a given key/value pair is present in
 *    the cache after the set call.  If a different value has been associated
 *    with the given key in the past then it is undefined which value, if any,
 *    is associated with the key after the set call.  Note that while there are
 *    no guarantees, the cache implementation should attempt to cache the most
 *    recently set value for a given key.
 *
 * for this reason, because binning pass variants share const_state with
 * their draw-pass counterpart, both variants are serialized together.
 */

#ifdef __APPLE__
#include <dlfcn.h>
#include <stdlib.h>
#include <mach-o/loader.h>
#include <sys/stat.h>
#include <unistd.h>
#include "util/u_process.h"

#define ANNIBALE_IR3_CACHE_DIR "/private/var/db/annibale-ir3cache"

static unsigned ir3_cache_hits;
static unsigned ir3_cache_stores;

static void
ir3_cache_note(bool hit)
{
   unsigned h = hit ? p_atomic_inc_return(&ir3_cache_hits) : p_atomic_read(&ir3_cache_hits);
   unsigned s = hit ? p_atomic_read(&ir3_cache_stores) : p_atomic_inc_return(&ir3_cache_stores);
   unsigned total = h + s;

   if (total == 1 || total == 8 || total == 32 || (total % 64) == 0) {
      printf("ir3 cache[%s %d]: %u hits, %u stores\n",
             util_get_process_name(), getpid(), h, s);
      fflush(stdout);
   }
}

static const uint8_t *
get_darwin_macho_uuid(const void *addr, unsigned *uuid_len)
{
   Dl_info info;
   if (!dladdr(addr, &info) || !info.dli_fbase)
      return NULL;

   const struct mach_header_64 *header = (const struct mach_header_64 *)info.dli_fbase;
   if (header->magic != MH_MAGIC_64)
      return NULL;

   const uint8_t *cmd_ptr = (const uint8_t *)(header + 1);
   for (uint32_t i = 0; i < header->ncmds; i++) {
      const struct load_command *cmd = (const struct load_command *)cmd_ptr;
      if (cmd->cmd == LC_UUID) {
         const struct uuid_command *ucmd = (const struct uuid_command *)cmd;
         *uuid_len = sizeof(ucmd->uuid);
         return ucmd->uuid;
      }
      cmd_ptr += cmd->cmdsize;
   }
   return NULL;
}
#endif

void
ir3_disk_cache_init(struct ir3_compiler *compiler)
{
   if ((ir3_shader_debug & IR3_DBG_NOCACHE) || getenv("ANNIBALE_DUMP_FS"))
      return;

   const char *renderer = fd_dev_name(compiler->dev_id);
   const uint8_t *build_id_bytes = NULL;
   unsigned build_id_len = 0;

#ifdef __APPLE__
   build_id_bytes = get_darwin_macho_uuid((const void *)ir3_disk_cache_init, &build_id_len);
   if (!build_id_bytes || build_id_len == 0)
      return;

   if (!getenv("MESA_SHADER_CACHE_DIR")) {
      char uuid_str[37];
      snprintf(uuid_str, sizeof(uuid_str),
               "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x",
               build_id_bytes[0], build_id_bytes[1], build_id_bytes[2], build_id_bytes[3],
               build_id_bytes[4], build_id_bytes[5], build_id_bytes[6], build_id_bytes[7],
               build_id_bytes[8], build_id_bytes[9], build_id_bytes[10], build_id_bytes[11],
               build_id_bytes[12], build_id_bytes[13], build_id_bytes[14], build_id_bytes[15]);
      char cache_dir[256];
      snprintf(cache_dir, sizeof(cache_dir), "%s/%s", ANNIBALE_IR3_CACHE_DIR, uuid_str);
      mkdir(ANNIBALE_IR3_CACHE_DIR, 0777);
      chmod(ANNIBALE_IR3_CACHE_DIR, 0777);
      mkdir(cache_dir, 0777);
      chmod(cache_dir, 0777);
      setenv("MESA_SHADER_CACHE_DIR", cache_dir, 1);
   }
#else
   const struct build_id_note *note =
      build_id_find_nhdr_for_addr(ir3_disk_cache_init);
   build_id_len = build_id_length(note);
   assert(note && build_id_len == BUILD_ID_EXPECTED_HASH_LENGTH); /* sha1 */

   build_id_bytes = build_id_data(note);
   assert(build_id_bytes);
#endif

   blake3_hasher ctx;
   uint8_t blake3[BLAKE3_KEY_LEN];
   _mesa_blake3_init(&ctx);
   _mesa_blake3_update(&ctx, build_id_bytes, build_id_len);
   _mesa_blake3_update(&ctx, &compiler->options.uche_trap_base,
                     sizeof(compiler->options.uche_trap_base));
   _mesa_blake3_final(&ctx, blake3);

   char timestamp[BLAKE3_HEX_LEN];
   _mesa_blake3_format(timestamp, blake3);

   uint64_t driver_flags = ir3_shader_debug_hash_key();
   compiler->disk_cache = disk_cache_create(renderer, timestamp, driver_flags);
}

void
ir3_disk_cache_init_shader_key(struct ir3_compiler *compiler,
                               struct ir3_shader *shader)
{
   if (!compiler->disk_cache && !ir3_shader_bisect_need_shader_key())
      return;

   blake3_hasher ctx;

   _mesa_blake3_init(&ctx);

   /* Serialize the NIR to a binary blob that we can hash for the disk
    * cache.  Drop unnecessary information (like variable names)
    * so the serialized NIR is smaller, and also to let us detect more
    * isomorphic shaders when hashing, increasing cache hits.
    */
   struct blob blob;
   blob_init(&blob);
   nir_serialize(&blob, shader->nir, true);
   _mesa_blake3_update(&ctx, blob.data, blob.size);
   blob_finish(&blob);

   _mesa_blake3_update(&ctx, &shader->options.api_wavesize,
                     sizeof(shader->options.api_wavesize));
   _mesa_blake3_update(&ctx, &shader->options.real_wavesize,
                     sizeof(shader->options.real_wavesize));
   _mesa_blake3_update(&ctx, &shader->options.nir_options,
                     sizeof(shader->options.nir_options));

   /* Note that on some gens stream-out is lowered in ir3 to stg.  For later
    * gens we maybe don't need to include stream-out in the cache key.
    */
   _mesa_blake3_update(&ctx, &shader->stream_output,
                     sizeof(shader->stream_output));

   _mesa_blake3_final(&ctx, shader->cache_key);
}

static void
compute_variant_key(struct ir3_shader *shader, struct ir3_shader_variant *v,
                    cache_key cache_key)
{
   struct blob blob;
   blob_init(&blob);

   blob_write_bytes(&blob, &shader->cache_key, sizeof(shader->cache_key));
   blob_write_bytes(&blob, &v->key, sizeof(v->key));
   blob_write_uint8(&blob, v->binning_pass);

   disk_cache_compute_key(shader->compiler->disk_cache, blob.data, blob.size,
                          cache_key);

   blob_finish(&blob);
}

static void
retrieve_variant(struct blob_reader *blob, struct ir3_shader_variant *v)
{
   blob_copy_bytes(blob, VARIANT_CACHE_PTR(v), VARIANT_CACHE_SIZE);

   /*
    * pointers need special handling:
    */

   v->bin = rzalloc_size(v, v->info.size);
   blob_copy_bytes(blob, v->bin, v->info.size);

   if (!v->binning_pass) {
      blob_copy_bytes(blob, v->const_state, sizeof(*v->const_state));
   }

   if (!v->compiler->info->props.load_shader_consts_via_preamble) {
      v->imm_state.size = blob_read_uint32(blob);
      v->imm_state.count = v->imm_state.size;
      uint32_t immeds_sz = v->imm_state.size * sizeof(v->imm_state.values[0]);
      v->imm_state.values = ralloc_size(v, immeds_sz);
      blob_copy_bytes(blob, v->imm_state.values, immeds_sz);
   }
}

static void
store_variant(struct blob *blob, const struct ir3_shader_variant *v)
{
   blob_write_bytes(blob, VARIANT_CACHE_PTR(v), VARIANT_CACHE_SIZE);

   /*
    * pointers need special handling:
    */

   blob_write_bytes(blob, v->bin, v->info.size);

   /* No saving constant_data, it's already baked into bin at this point. */

   if (!v->binning_pass) {
      blob_write_bytes(blob, v->const_state, sizeof(*v->const_state));
   }

   /* When load_shader_consts_via_preamble, immediates are loaded in the
    * preamble and hence part of bin.
    */
   if (!v->compiler->info->props.load_shader_consts_via_preamble) {
      blob_write_uint32(blob, v->imm_state.size);
      uint32_t immeds_sz = v->imm_state.size * sizeof(v->imm_state.values[0]);
      blob_write_bytes(blob, v->imm_state.values, immeds_sz);
   }
}

struct ir3_shader_variant *
ir3_retrieve_variant(struct blob_reader *blob, struct ir3_compiler *compiler,
                     void *mem_ctx)
{
   struct ir3_shader_variant *v = rzalloc_size(mem_ctx, sizeof(*v));

   v->id = 0;
   v->compiler = compiler;
   v->binning_pass = false;
   v->nonbinning = NULL;
   v->binning = NULL;
   blob_copy_bytes(blob, &v->key, sizeof(v->key));
   v->type = blob_read_uint32(blob);
   v->mergedregs = blob_read_uint32(blob);
   v->const_state = rzalloc_size(v, sizeof(*v->const_state));

   retrieve_variant(blob, v);

   if (v->type == MESA_SHADER_VERTEX && ir3_has_binning_vs(&v->key)) {
      v->binning = rzalloc_size(v, sizeof(*v->binning));
      v->binning->id = 0;
      v->binning->compiler = compiler;
      v->binning->binning_pass = true;
      v->binning->nonbinning = v;
      v->binning->key = v->key;
      v->binning->type = MESA_SHADER_VERTEX;
      v->binning->mergedregs = v->mergedregs;
      v->binning->const_state = v->const_state;

      retrieve_variant(blob, v->binning);
   }
   
   return v;
}

void
ir3_store_variant(struct blob *blob, const struct ir3_shader_variant *v)
{
   blob_write_bytes(blob, &v->key, sizeof(v->key));
   blob_write_uint32(blob, v->type);
   blob_write_uint32(blob, v->mergedregs);

   store_variant(blob, v);

   if (v->type == MESA_SHADER_VERTEX && ir3_has_binning_vs(&v->key)) {
      store_variant(blob, v->binning);
   }
}

bool
ir3_disk_cache_retrieve(struct ir3_shader *shader,
                        struct ir3_shader_variant *v)
{
   if (getenv("ANNIBALE_DUMP_FS") || getenv("ANNIBALE_IR3_FLAGS"))
      return false;
   if (!shader->compiler->disk_cache)
      return false;

   cache_key cache_key;

   compute_variant_key(shader, v, cache_key);

   if (debug) {
      char blake3[BLAKE3_HEX_LEN];
      _mesa_blake3_format(blake3, cache_key);
      fprintf(stderr, "[mesa disk cache] retrieving variant %s: ", blake3);
   }

   size_t size;
   void *buffer = disk_cache_get(shader->compiler->disk_cache, cache_key, &size);

   if (debug)
      fprintf(stderr, "%s\n", buffer ? "found" : "missing");

   if (!buffer)
      return false;

   struct blob_reader blob;
   blob_reader_init(&blob, buffer, size);

   retrieve_variant(&blob, v);

   if (v->binning)
      retrieve_variant(&blob, v->binning);

   free(buffer);

#ifdef __APPLE__
   ir3_cache_note(true);
#endif

   return true;
}

void
ir3_disk_cache_store(struct ir3_shader *shader,
                     struct ir3_shader_variant *v)
{
   if (!shader->compiler->disk_cache)
      return;

   cache_key cache_key;

   compute_variant_key(shader, v, cache_key);

   if (debug) {
      char blake3[BLAKE3_HEX_LEN];
      _mesa_blake3_format(blake3, cache_key);
      fprintf(stderr, "[mesa disk cache] storing variant %s\n", blake3);
   }

   struct blob blob;
   blob_init(&blob);

   store_variant(&blob, v);

   if (v->binning)
      store_variant(&blob, v->binning);

   disk_cache_put(shader->compiler->disk_cache, cache_key, blob.data, blob.size, NULL);
   blob_finish(&blob);
#ifdef __APPLE__
   ir3_cache_note(false);
#endif
}
