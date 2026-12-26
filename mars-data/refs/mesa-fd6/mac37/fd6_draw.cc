/*
 * Copyright © 2016 Rob Clark <robclark@freedesktop.org>
 * Copyright © 2018 Google, Inc.
 * SPDX-License-Identifier: MIT
 *
 * Authors:
 *    Rob Clark <robclark@freedesktop.org>
 */

#include <errno.h>

#include "pipe/p_state.h"
#include "util/perf_draw.h"
#include "util/u_memory.h"
#include "util/u_prim.h"
#include "util/u_string.h"

#include "freedreno_blitter.h"
#include "freedreno_resource.h"
#include "freedreno_state.h"

#include "fd6_barrier.h"
#include "fd6_blend.h"
#include "fd6_blitter.h"
#include "fd6_context.h"
#include "fd6_draw.h"
#include "fd6_emit.h"
#include "fd6_program.h"
#include "fd6_screen.h"
#include "fd6_vsc.h"
#include "fd6_zsa.h"

#include "fd6_pack.h"

extern "C" void annibale_fs_dump_flush(void);

enum draw_type {
   DRAW_DIRECT_OP_NORMAL,
   DRAW_DIRECT_OP_INDEXED,
   DRAW_INDIRECT_OP_XFB,
   DRAW_INDIRECT_OP_INDIRECT_COUNT_INDEXED,
   DRAW_INDIRECT_OP_INDIRECT_COUNT,
   DRAW_INDIRECT_OP_INDEXED,
   DRAW_INDIRECT_OP_NORMAL,
};

static inline bool
is_indirect(enum draw_type type)
{
   return type >= DRAW_INDIRECT_OP_XFB;
}

static inline bool
is_indexed(enum draw_type type)
{
   switch (type) {
   case DRAW_DIRECT_OP_INDEXED:
   case DRAW_INDIRECT_OP_INDIRECT_COUNT_INDEXED:
   case DRAW_INDIRECT_OP_INDEXED:
      return true;
   default:
      return false;
   }
}

static void
draw_emit_xfb(struct fd_context *ctx, fd_cs &cs,
              struct CP_DRAW_INDX_OFFSET_0 *draw0,
              const struct pipe_draw_info *info,
              const struct pipe_draw_indirect_info *indirect)
{
   struct fd_stream_output_target *target =
      fd_stream_output_target(indirect->count_from_stream_output);
   struct fd_resource *offset = fd_resource(target->offset_buf);

   if (ctx->screen->info->props.draw_auto_stale_stride_quirk)
      fd_pkt4(cs, 1).add(A6XX_PC_AUTO_VERTEX_STRIDE(target->stride));

   fd_pkt7(cs, CP_DRAW_AUTO, 6)
      .add(pack_CP_DRAW_INDX_OFFSET_0(*draw0))
      .add(CP_DRAW_AUTO_1(info->instance_count))
      .add(CP_DRAW_AUTO_NUM_VERTICES_BASE(offset->bo, 0))
      /* byte counter offset subtracted from the value read from above.  The
       * CP shifts it right by two before the subtraction on both a6xx and
       * a7xx, which cancels out against the units of the counter in either
       * case, so this stays in bytes.
       */
      .add(CP_DRAW_AUTO_4(target->base.buffer_offset))
      .add(CP_DRAW_AUTO_5(target->stride));
}

static inline unsigned
max_indices(const struct pipe_draw_info *info, unsigned index_offset)
{
   struct pipe_resource *idx = info->index.resource;

   assert((info->index_size == 1) ||
          (info->index_size == 2) ||
          (info->index_size == 4));

   /* Conceptually we divide by the index_size.  But if we had
    * log2(index_size) we could convert that into a right-shift
    * instead.  Conveniently the index_size will only be 1, 2,
    * or 4.  And dividing by two (right-shift by one) gives us
    * the same answer for those three values.  So instead of
    * divide we can do two right-shifts.
    */
   unsigned index_size_shift = info->index_size >> 1;
   return (idx->width0 - index_offset) >> index_size_shift;
}

template <draw_type DRAW>
static void
draw_emit_indirect(fd_cs &cs, struct CP_DRAW_INDX_OFFSET_0 *draw0,
                   const struct pipe_draw_info *info,
                   const struct pipe_draw_indirect_info *indirect,
                   unsigned index_offset, uint32_t driver_param)
{
   struct fd_resource *ind = fd_resource(indirect->buffer);

   if (DRAW == DRAW_INDIRECT_OP_INDIRECT_COUNT_INDEXED) {
      struct fd_resource *count_buf = fd_resource(indirect->indirect_draw_count);
      struct pipe_resource *idx = info->index.resource;

      fd_pkt7(cs, CP_DRAW_INDIRECT_MULTI, 11)
         .add(pack_CP_DRAW_INDX_OFFSET_0(*draw0))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_1(
            .opcode = INDIRECT_OP_INDIRECT_COUNT_INDEXED,
            .dst_off = driver_param,
         ))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_DRAW_COUNT(indirect->draw_count))
         .add(INDIRECT_OP_INDIRECT_COUNT_INDEXED_CP_DRAW_INDIRECT_MULTI_INDEX(
            fd_resource(idx)->bo, index_offset
         ))
         .add(INDIRECT_OP_INDIRECT_COUNT_INDEXED_CP_DRAW_INDIRECT_MULTI_MAX_INDICES(
            max_indices(info, index_offset)
         ))
         .add(INDIRECT_OP_INDIRECT_COUNT_INDEXED_CP_DRAW_INDIRECT_MULTI_INDIRECT(
            ind->bo, indirect->offset
         ))
         .add(INDIRECT_OP_INDIRECT_COUNT_INDEXED_CP_DRAW_INDIRECT_MULTI_INDIRECT_COUNT(
            count_buf->bo, indirect->indirect_draw_count_offset
         ))
         .add(INDIRECT_OP_INDIRECT_COUNT_INDEXED_CP_DRAW_INDIRECT_MULTI_STRIDE(
            indirect->stride
         ));
   } else if (DRAW == DRAW_INDIRECT_OP_INDEXED) {
      struct pipe_resource *idx = info->index.resource;

      fd_pkt7(cs, CP_DRAW_INDIRECT_MULTI, 9)
         .add(pack_CP_DRAW_INDX_OFFSET_0(*draw0))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_1(
            .opcode = INDIRECT_OP_INDEXED,
            .dst_off = driver_param,
         ))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_DRAW_COUNT(indirect->draw_count))
         //index va
         .add(INDIRECT_OP_INDEXED_CP_DRAW_INDIRECT_MULTI_INDEX(
            fd_resource(idx)->bo, index_offset
         ))
         //max indices
         .add(INDIRECT_OP_INDEXED_CP_DRAW_INDIRECT_MULTI_MAX_INDICES(
            max_indices(info, index_offset)
         ))
         .add(INDIRECT_OP_INDEXED_CP_DRAW_INDIRECT_MULTI_INDIRECT(
            ind->bo, indirect->offset
         ))
         .add(INDIRECT_OP_INDEXED_CP_DRAW_INDIRECT_MULTI_STRIDE(
            indirect->stride
         ));
   }  else if(DRAW == DRAW_INDIRECT_OP_INDIRECT_COUNT) {
      struct fd_resource *count_buf = fd_resource(indirect->indirect_draw_count);

      fd_pkt7(cs, CP_DRAW_INDIRECT_MULTI, 8)
         .add(pack_CP_DRAW_INDX_OFFSET_0(*draw0))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_1(
            .opcode = INDIRECT_OP_INDIRECT_COUNT,
            .dst_off = driver_param,
         ))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_DRAW_COUNT(indirect->draw_count))
         .add(INDIRECT_OP_INDIRECT_COUNT_CP_DRAW_INDIRECT_MULTI_INDIRECT(
            ind->bo, indirect->offset
         ))
         .add(INDIRECT_OP_INDIRECT_COUNT_CP_DRAW_INDIRECT_MULTI_INDIRECT_COUNT(
            count_buf->bo, indirect->indirect_draw_count_offset
         ))
         .add(INDIRECT_OP_INDIRECT_COUNT_CP_DRAW_INDIRECT_MULTI_STRIDE(
            indirect->stride
         ));
   } else if (DRAW == DRAW_INDIRECT_OP_NORMAL) {
      fd_pkt7(cs, CP_DRAW_INDIRECT_MULTI, 6)
         .add(pack_CP_DRAW_INDX_OFFSET_0(*draw0))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_1(
            .opcode = INDIRECT_OP_NORMAL,
            .dst_off = driver_param,
         ))
         .add(A6XX_CP_DRAW_INDIRECT_MULTI_DRAW_COUNT(indirect->draw_count))
         .add(INDIRECT_OP_NORMAL_CP_DRAW_INDIRECT_MULTI_INDIRECT(
            ind->bo, indirect->offset
         ))
         .add(INDIRECT_OP_NORMAL_CP_DRAW_INDIRECT_MULTI_STRIDE(
            indirect->stride
         ));
   }
}

template <draw_type DRAW>
static void
draw_emit(fd_cs &cs, struct CP_DRAW_INDX_OFFSET_0 *draw0,
          const struct pipe_draw_info *info,
          const struct pipe_draw_start_count_bias *draw, unsigned index_offset)
{
   if (DRAW == DRAW_DIRECT_OP_INDEXED) {
      assert(!info->has_user_indices);

      struct pipe_resource *idx_buffer = info->index.resource;

      fd_pkt7(cs, CP_DRAW_INDX_OFFSET, 7)
         .add(pack_CP_DRAW_INDX_OFFSET_0(*draw0))
         .add(CP_DRAW_INDX_OFFSET_1(.num_instances = info->instance_count))
         .add(CP_DRAW_INDX_OFFSET_2(.num_indices = draw->count))
         .add(CP_DRAW_INDX_OFFSET_3(.first_indx = draw->start))
         .add(A5XX_CP_DRAW_INDX_OFFSET_INDX_BASE(
            fd_resource(idx_buffer)->bo,
            index_offset
         ))
         .add(A5XX_CP_DRAW_INDX_OFFSET_6(.max_indices = max_indices(info, index_offset)));
   } else if (DRAW == DRAW_DIRECT_OP_NORMAL) {
      fd_pkt7(cs, CP_DRAW_INDX_OFFSET, 3)
         .add(pack_CP_DRAW_INDX_OFFSET_0(*draw0))
         .add(CP_DRAW_INDX_OFFSET_1(.num_instances = info->instance_count))
         .add(CP_DRAW_INDX_OFFSET_2(.num_indices = draw->count));
   }
}

static void
fixup_draw_state(struct fd_context *ctx, struct fd6_emit *emit) assert_dt
{
   if (ctx->last.dirty ||
       (ctx->last.primitive_restart != emit->primitive_restart)) {
      /* rasterizer state is effected by primitive-restart: */
      fd_context_dirty(ctx, FD_DIRTY_RASTERIZER);
      ctx->last.primitive_restart = emit->primitive_restart;
   }
}

/* The program-state segment holds most of every slow draw measured so far. These marks split it at
 * the calls that stand on their own; the recorder is the caller's cursor, so an inner mark lands in
 * the same list as the draw's own segments. */
struct fd_draw_state_seg {
   const char *name;
   uint64_t us;
};

struct fd_draw_seg_recorder {
   struct fd_draw_state_seg *segs;
   unsigned *count;
   uint64_t *cursor;
};

static void
fd_seg_mark(struct fd_draw_seg_recorder *rec, const char *name)
{
   uint64_t now = fd_perf_us();

   if (rec->count && *rec->count < 20) {
      rec->segs[*rec->count].name = name;
      rec->segs[*rec->count].us = now - *rec->cursor;
      (*rec->count)++;
   }
   *rec->cursor = now;
}

/* ir3_cache_lookup, which the program-state segment spends its time in, takes no recorder: it is
 * shared with other drivers. This hook and the pointer let it add marks to the active draw's cursor
 * and cost one test on every other draw. */
static struct fd_draw_seg_recorder *fd_active_rec;

extern "C" void
fd6_seg_mark_hook(const char *name)
{
   if (fd_active_rec)
      fd_seg_mark(fd_active_rec, name);
}

template <fd6_pipeline_type PIPELINE>
static const struct fd6_program_state *
get_program_state(struct fd_context *ctx, const struct pipe_draw_info *info,
                  struct fd_draw_seg_recorder *rec)
   assert_dt
{
   struct fd6_context *fd6_ctx = fd6_context(ctx);

   if (fd_perf_on())
      fd_perf_progs++;

   struct ir3_cache_key key = {
         .vs = (struct ir3_shader_state *)ctx->prog.vs,
         .gs = (struct ir3_shader_state *)ctx->prog.gs,
         .fs = (struct ir3_shader_state *)ctx->prog.fs,
         .clip_plane_enable = ctx->rasterizer->clip_plane_enable,
         .patch_vertices = HAS_TESS_GS ? ctx->patch_vertices : 0,
   };

   /* Some gcc versions get confused about designated order, so workaround
    * by not initializing these inline:
    */
   key.key.ucp_enables = ctx->rasterizer->clip_plane_enable;
   key.key.msaa = (ctx->framebuffer.samples > 1);
   key.key.rasterflat = ctx->rasterizer->flatshade;

   if (unlikely(ctx->screen->driconf.dual_color_blend_by_location)) {
      struct fd6_blend_stateobj *blend = fd6_blend_stateobj(ctx->blend);
      key.key.force_dual_color_blend = blend->use_dual_src_blend;
   }

   if (PIPELINE == HAS_TESS_GS) {
      if (info->mode == MESA_PRIM_PATCHES) {
         struct shader_info *gs_info =
               ir3_get_shader_info((struct ir3_shader_state *)ctx->prog.gs);

         key.hs = (struct ir3_shader_state *)ctx->prog.hs;
         key.ds = (struct ir3_shader_state *)ctx->prog.ds;

         struct shader_info *ds_info = ir3_get_shader_info(key.ds);
         key.key.tessellation = ir3_tess_mode(ds_info->tess._primitive_mode);

         struct shader_info *fs_info = ir3_get_shader_info(key.fs);
         key.key.tcs_store_primid =
               BITSET_TEST(ds_info->system_values_read, SYSTEM_VALUE_PRIMITIVE_ID) ||
               (gs_info && BITSET_TEST(gs_info->system_values_read, SYSTEM_VALUE_PRIMITIVE_ID)) ||
               (fs_info && (fs_info->inputs_read & (1ull << VARYING_SLOT_PRIMITIVE_ID)));
      }

      if (key.gs) {
         key.key.has_gs = true;
      }
   }

   fd_seg_mark(rec, "prog_key");

   ir3_fixup_shader_state(&ctx->base, &key.key);
   fd_seg_mark(rec, "prog_fixup");

   if (ctx->gen_dirty & BIT(FD6_GROUP_PROG)) {
      if (fd_perf_on())
         fd_perf_variants++;
      struct ir3_program_state *s = ir3_cache_lookup(
            ctx->shader_cache, &key, &ctx->debug);
      fd_seg_mark(rec, "prog_lookup");
      fd6_ctx->prog = fd6_program_state(s);
      fd_seg_mark(rec, "prog_variant");
   }

   return fd6_ctx->prog;
}

template <chip CHIP>
static void
flush_streamout(struct fd_context *ctx, fd_cs &cs, struct fd6_emit *emit)
   assert_dt
{
   if (!emit->streamout_mask)
      return;

   for (unsigned i = 0; i < PIPE_MAX_SO_BUFFERS; i++) {
      if (emit->streamout_mask & (1 << i)) {
         enum fd_gpu_event evt = (enum fd_gpu_event)(FD_FLUSH_SO_0 + i);
         fd6_event_write<CHIP>(ctx, cs, evt);
      }
   }
}

/* Segments of draw_vbos<>, read with the wall clock only. Each stamp used to read this thread's CPU
 * time (thread_info) and the process's fault count (getrusage) as well, eight of each per draw, and
 * those calls cost more than the draw (kernel-12377-cmd36-bo10). */
struct fd_draw_stamp {
   uint64_t wall;
};

static struct fd_draw_stamp
fd_draw_stamp_take(void)
{
   return (struct fd_draw_stamp){ fd_perf_us() };
}

static void
fd_draw_seg_say(const char *what, const struct fd_draw_stamp *began, const struct fd_draw_stamp *ended)
{
   uint64_t wall = ended->wall - began->wall;

   /* 50,000 microseconds of the clock fd_perf_us reads, now real microseconds. */
   if (wall > 50000) {
      printf("fd draw seg slow: %s wall %llu us\n", what, (unsigned long long) wall);
      fflush(stdout);
   }
}

template <chip CHIP, fd6_pipeline_type PIPELINE, draw_type DRAW>
static void
draw_vbos(struct fd_context *ctx, const struct pipe_draw_info *info,
          unsigned drawid_offset,
          const struct pipe_draw_indirect_info *indirect,
          const struct pipe_draw_start_count_bias *draws,
          unsigned num_draws,
          unsigned index_offset)
   assert_dt
{
   static uint64_t fd_draw_vbos_calls;

   struct fd6_context *fd6_ctx = fd6_context(ctx);
   struct fd6_emit emit;
   fd6_emit_section emit_section(ctx);

   {
      static const char *skip;
      static int skip_ready;
      if (!skip_ready) {
         skip = getenv("ANNIBALE_SKIP_DRAW");
         skip_ready = 1;
      }
      if (skip && skip[0] && ctx->prog.fs) {
         struct ir3_shader *fsh = ir3_get_shader((struct ir3_shader_state *)ctx->prog.fs);
         if (fsh && fsh->nir && fsh->nir->info.name && strstr(fsh->nir->info.name, skip))
            return;
      }
   }

   /* The state emission between here and the first draw_emit is where the sleeps measured so far
    * have to be: the three segments after the emit printed nothing while this function's own span
    * printed on every slow draw. The counter says the probe ran at all, which a threshold alone
    * cannot. */
   struct fd_draw_stamp entry = fd_draw_stamp_take();
   bool state_said = false;

   /* A cursor over the state emission, advanced after every call that stands on its own. Which calls
    * those are follows the code rather than a list written here, so a branch that changes the count
    * changes the line and not the probe. Wall clock only: cpu and flt already ride on the state
    * line, and eight of each would bury the number that matters. */
   struct fd_draw_state_seg segs[20];
   unsigned seg_count = 0;
   uint64_t cursor = entry.wall;
   struct fd_draw_seg_recorder rec = { segs, &seg_count, &cursor };

   auto mark = [&](const char *name) {
      uint64_t now = fd_perf_us();

      if (seg_count < 20) {
         segs[seg_count].name = name;
         segs[seg_count].us = now - cursor;
         seg_count++;
      }
      cursor = now;
   };

   auto say_state = [&]() {
      uint64_t total = cursor - entry.wall;

      if (total > 50000) {
         printf("fd draw state segs: total %llu us;", (unsigned long long) total);
         for (unsigned i = 0; i < seg_count; i++)
            printf(" %s %llu", segs[i].name, (unsigned long long) segs[i].us);
         printf("\n");
         fflush(stdout);
      }
   };

   if (++fd_draw_vbos_calls % 1000 == 0) {
      printf("fd draw vbos calls %llu\n", (unsigned long long) fd_draw_vbos_calls);
      fflush(stdout);
   }

   emit.ctx = ctx;
   emit.info = info;
   emit.indirect = indirect;
   emit.draw = NULL;
   emit.rasterflat = ctx->rasterizer->flatshade;
   emit.sprite_coord_enable = ctx->rasterizer->sprite_coord_enable;
   emit.sprite_coord_mode = ctx->rasterizer->sprite_coord_mode;
   emit.primitive_restart = info->primitive_restart && is_indexed(DRAW);
   emit.state.num_groups = 0;
   emit.streamout_mask = 0;
   emit.prog = NULL;
   emit.draw_id = 0;

   if (!(ctx->prog.vs && ctx->prog.fs))
      return;

   if (PIPELINE == HAS_TESS_GS) {
      if ((info->mode == MESA_PRIM_PATCHES) || ctx->prog.gs) {
         ctx->gen_dirty |= BIT(FD6_GROUP_PRIMITIVE_PARAMS);
      }
   }

   if ((PIPELINE == NO_TESS_GS) && !is_indirect(DRAW)) {
      fd6_vsc_update_sizes(ctx->batch, info, &draws[0]);
   }
   mark("vsc_sizes");

   /* If PROG state (which will mark PROG_KEY dirty) or any state that the
    * key depends on, is dirty, then we actually need to construct the shader
    * key, figure out if we need a new variant, and lookup the PROG state.
    * Otherwise we can just use the previous prog state.
    */
   if (unlikely(ctx->gen_dirty & BIT(FD6_GROUP_PROG_KEY))) {
      fd_active_rec = &rec;
      emit.prog = get_program_state<PIPELINE>(ctx, info, &rec);
      fd_active_rec = NULL;
   } else {
      emit.prog = fd6_ctx->prog;
   }
   mark("prog_state");

   if (fd_perf_on())
      fd_perf_current.prog = fd_perf_us();

   /* bail if compile failed: */
   if (!emit.prog)
      return;

   fixup_draw_state(ctx, &emit);
   mark("fixup_state");

   /* *after* fixup_shader_state(): */
   emit.dirty_groups = ctx->gen_dirty;
   {
      static int alldirty = -1;
      if (alldirty < 0) {
         const char *e = getenv("ANNIBALE_ALLDIRTY");
         alldirty = e && e[0] == '1';
      }
      if (alldirty)
         emit.dirty_groups = ctx->gen_all_dirty;
      static int const_always = -1;
      if (const_always < 0) {
         const char *e = getenv("ANNIBALE_CONST_ALWAYS");
         const_always = e && e[0] == '1';
      }
      if (const_always)
         emit.dirty_groups |= BIT(FD6_GROUP_CONST);
   }

   emit.vs = fd6_emit_get_prog(&emit)->vs;
   if (PIPELINE == HAS_TESS_GS) {
      emit.hs = fd6_emit_get_prog(&emit)->hs;
      emit.ds = fd6_emit_get_prog(&emit)->ds;
      emit.gs = fd6_emit_get_prog(&emit)->gs;
   } else {
      emit.hs = NULL;
      emit.ds = NULL;
      emit.gs = NULL;
   }
   emit.fs = fd6_emit_get_prog(&emit)->fs;

   annibale_fs_dump_flush();

   {
      static int dumptex = -1;
      if (dumptex < 0) {
         const char *e = getenv("ANNIBALE_DUMP_TEX");
         dumptex = e && e[0] == '1';
      }
      const char *nm = (emit.fs && emit.fs->shader && emit.fs->shader->nir &&
                        emit.fs->shader->nir->info.name) ?
                       emit.fs->shader->nir->info.name : NULL;
      if (dumptex && nm && strstr(nm, "glass_background")) {
         static uint64_t seen_sig[32];
         static int seen_n;
         struct pipe_framebuffer_state *pfb = &ctx->batch->framebuffer;
         struct fd_texture_stateobj *ts = &ctx->tex[MESA_SHADER_FRAGMENT];
         struct fd_constbuf_stateobj *csb = &ctx->constbuf[MESA_SHADER_FRAGMENT];
         uint64_t sig = 1469598103934665603ull;
         for (unsigned i = 0; i < 8; i++) {
            struct pipe_sampler_view *sv = ts->textures[i];
            uint64_t v = sv && sv->texture ? (uint64_t)(uintptr_t)sv->texture : 0;
            sig = (sig ^ v) * 1099511628211ull;
            if (csb->cb[i].buffer || csb->cb[i].user_buffer) {
               sig = (sig ^ (uint64_t)(uintptr_t)csb->cb[i].buffer) * 1099511628211ull;
               sig = (sig ^ (uint64_t)(uintptr_t)csb->cb[i].user_buffer) * 1099511628211ull;
            }
         }
         sig ^= (uint64_t)(int)emit.fs->fb_read | ((uint64_t)(int)emit.fs->bindless_ibo << 1);
         bool seen = false;
         for (int k = 0; k < seen_n; k++)
            if (seen_sig[k] == sig) seen = true;
         if (!seen) {
            if (seen_n < 32) seen_sig[seen_n++] = sig;
            printf("annibale: glasstex %s fb_read %d bindless_ibo %d\n",
                   nm, (int)emit.fs->fb_read, (int)emit.fs->bindless_ibo);
            for (unsigned i = 0; i < 8; i++) {
               struct pipe_sampler_view *sv = ts->textures[i];
               if (sv && sv->texture) {
                  struct fd_resource *r = fd_resource(sv->texture);
                  printf("annibale: glasstex   tex%u fmt %u %ux%u rsc %p bo %p\n", i,
                         (unsigned)sv->format, sv->texture->width0, sv->texture->height0,
                         (void *)sv->texture, r ? (void *)r->bo : NULL);
               } else {
                  printf("annibale: glasstex   tex%u none\n", i);
               }
            }
            for (unsigned i = 0; i < 8; i++) {
               struct pipe_constant_buffer *cb = &csb->cb[i];
               if (cb->buffer || cb->user_buffer) {
                  struct fd_resource *r = cb->buffer ? fd_resource(cb->buffer) : NULL;
                  printf("annibale: glasstex   ubo%u en %d buf %p bo %p size %u user %p\n", i,
                         (int)!!(csb->enabled_mask & (1u << i)), (void *)cb->buffer,
                         r ? (void *)r->bo : NULL, cb->buffer_size, cb->user_buffer);
               }
            }
            if (ctx->blend) {
               const struct pipe_blend_state *bl = ctx->blend;
               for (unsigned i = 0; i < 2; i++) {
                  const struct pipe_rt_blend_state *rt = &bl->rt[i];
                  printf("annibale: glasstex   blend%u en %d rgb f%u s%u d%u alpha f%u s%u d%u mask %x\n",
                         i, (int)rt->blend_enable, rt->rgb_func, rt->rgb_src_factor,
                         rt->rgb_dst_factor, rt->alpha_func, rt->alpha_src_factor,
                         rt->alpha_dst_factor, rt->colormask);
               }
               printf("annibale: glasstex   blend dither %d a2c %d a2one %d coh %d\n",
                      (int)bl->dither, (int)bl->alpha_to_coverage, (int)bl->alpha_to_one,
                      (int)bl->blend_coherent);
            }
            struct fd_resource *c0 = pfb->nr_cbufs > 0 ? fd_resource(pfb->cbufs[0].texture) : NULL;
            struct fd_resource *c1 = pfb->nr_cbufs > 1 ? fd_resource(pfb->cbufs[1].texture) : NULL;
            printf("annibale: glasstex   cbuf0 rsc %p bo %p cbuf1 rsc %p bo %p\n",
                   pfb->nr_cbufs > 0 ? (void *)pfb->cbufs[0].texture : NULL,
                   c0 ? (void *)c0->bo : NULL,
                   pfb->nr_cbufs > 1 ? (void *)pfb->cbufs[1].texture : NULL,
                   c1 ? (void *)c1->bo : NULL);
            fflush(stdout);
         }
      }
   }

   {
      static int file_on = -1;
      static FILE *fp;
      static int dn;
      if (file_on < 0) {
         const char *e = getenv("ANNIBALE_DRAW_FILE");
         file_on = e && e[0] == '1';
         if (file_on) {
            static const char *paths[] = {
               "/private/var/db/annibale-ir3cache/annibale-draw.txt",
               "/tmp/annibale-draw.txt",
               "/private/var/db/annibale-draw.txt",
            };
            for (unsigned i = 0; i < sizeof(paths) / sizeof(paths[0]); i++) {
               fp = fopen(paths[i], "w");
               if (fp) {
                  printf("annibale: drawfile %s\n", paths[i]);
                  break;
               }
            }
            if (!fp)
               printf("annibale: drawfile fopen failed errno %d\n", errno);
         }
      }
      if (file_on && fp && dn < 2000) {
         struct pipe_framebuffer_state *pfb = &ctx->batch->framebuffer;
         if (pfb->width == 1320) {
            const char *nm = (emit.fs && emit.fs->shader && emit.fs->shader->nir &&
                              emit.fs->shader->nir->info.name) ?
                             emit.fs->shader->nir->info.name : "?";
            struct pipe_scissor_state *sc = fd_context_get_scissor(ctx);
            static int trig;
            unsigned sx0 = sc ? sc->minx : 0, sy0 = sc ? sc->miny : 0;
            unsigned sx1 = sc ? sc->maxx : 0, sy1 = sc ? sc->maxy : 0;
            if (!trig && strstr(nm, "glass_background") &&
                sx0 >= 380 && sx0 <= 420 && sy0 >= 776 && sy0 <= 816 &&
                sx1 >= 630 && sx1 <= 675 && sy1 >= 1050 && sy1 <= 1095)
               trig = 1;
            if (!trig)
               goto drawfile_done;
            fprintf(fp, "D %d b%u %s dg %x fbr %d sc %u,%u-%u,%u\n",
                    dn, ctx->batch->seqno, nm, (unsigned)emit.dirty_groups,
                    (int)emit.fs->fb_read, sx0, sy0, sx1, sy1);
            struct fd_constbuf_stateobj *csb = &ctx->constbuf[MESA_SHADER_FRAGMENT];
            for (unsigned ci = 0; ci < 8; ci++) {
               struct pipe_constant_buffer *cb = &csb->cb[ci];
               if (!cb->buffer && !cb->user_buffer)
                  continue;
               fprintf(fp, " C%u en%d off%u sz%u", ci,
                       (int)!!(csb->enabled_mask & (1u << ci)),
                       cb->buffer_offset, cb->buffer_size);
               if (cb->user_buffer) {
                  const uint32_t *u = (const uint32_t *)cb->user_buffer;
                  for (int k = 0; k < 8 && (unsigned)(k * 4) < cb->buffer_size; k++)
                     fprintf(fp, " %08x", u[k]);
               } else if (cb->buffer) {
                  struct fd_resource *r = fd_resource(cb->buffer);
                  uint8_t *map = r ? (uint8_t *)fd_bo_map(r->bo) : NULL;
                  unsigned nw = (ci == 1 && strstr(nm, "glass_background")) ? 64u : 8u;
                  if (map && cb->buffer_offset + nw * 4 <= fd_bo_size(r->bo)) {
                     uint32_t *u = (uint32_t *)(map + cb->buffer_offset);
                     for (unsigned k = 0; k < nw; k++)
                        fprintf(fp, " %08x", u[k]);
                  } else {
                     fprintf(fp, " mapfail bo %p", r ? (void *)r->bo : NULL);
                  }
               }
               fprintf(fp, "\n");
            }
            dn++;
            fflush(fp);
         }
      }
   drawfile_done:;
   }

   if (emit.prog->needs_driver_params || fd6_ctx->has_dp_state) {
      emit.draw = &draws[0];
      emit.dirty_groups |= BIT(FD6_GROUP_DRIVER_PARAMS);
   }

   /* If we are doing xfb, we need to emit the xfb state on every draw: */
   if (emit.prog->stream_output)
      emit.dirty_groups |= BIT(FD6_GROUP_SO);

   if (unlikely(ctx->stats_users > 0)) {
      ctx->stats.vs_regs += ir3_shader_halfregs(emit.vs);
      if (PIPELINE == HAS_TESS_GS) {
         ctx->stats.hs_regs += COND(emit.hs, ir3_shader_halfregs(emit.hs));
         ctx->stats.ds_regs += COND(emit.ds, ir3_shader_halfregs(emit.ds));
         ctx->stats.gs_regs += COND(emit.gs, ir3_shader_halfregs(emit.gs));
      }
      ctx->stats.fs_regs += ir3_shader_halfregs(emit.fs);
   }

   fd_cs cs(fd_batch_draw_probe(ctx->batch, "fd6_draw"));
   mark("cs_begin");

   struct CP_DRAW_INDX_OFFSET_0 draw0 = {
      .prim_type = ctx->screen->primtypes[info->mode],
      .vis_cull = USE_VISIBILITY,
      .gs_enable = !!ctx->prog.gs,
   };

   if (DRAW == DRAW_INDIRECT_OP_XFB) {
      draw0.source_select = DI_SRC_SEL_AUTO_XFB;
   } else if (DRAW == DRAW_DIRECT_OP_INDEXED ||
              DRAW == DRAW_INDIRECT_OP_INDIRECT_COUNT_INDEXED ||
              DRAW == DRAW_INDIRECT_OP_INDEXED) {
      draw0.source_select = DI_SRC_SEL_DMA;
      draw0.index_size = fd4_size2indextype(info->index_size);
   } else {
      draw0.source_select = DI_SRC_SEL_AUTO_INDEX;
   }

   if ((PIPELINE == HAS_TESS_GS) && (info->mode == MESA_PRIM_PATCHES)) {
      struct shader_info *ds_info =
            ir3_get_shader_info((struct ir3_shader_state *)ctx->prog.ds);
      unsigned tessellation = ir3_tess_mode(ds_info->tess._primitive_mode);

      uint32_t factor_stride = ir3_tess_factor_stride(tessellation);

      STATIC_ASSERT(IR3_TESS_ISOLINES == TESS_ISOLINES + 1);
      STATIC_ASSERT(IR3_TESS_TRIANGLES == TESS_TRIANGLES + 1);
      STATIC_ASSERT(IR3_TESS_QUADS == TESS_QUADS + 1);
      draw0.patch_type = (enum a6xx_patch_type)(tessellation - 1);

      draw0.prim_type = (enum pc_di_primtype)(DI_PT_PATCHES0 + ctx->patch_vertices);
      draw0.tess_enable = true;

      /* maximum number of patches that can fit in tess factor/param buffers */
      uint32_t subdraw_size = MIN2(FD6_TESS<CHIP>::FACTOR_SIZE / factor_stride,
                                   FD6_TESS<CHIP>::PARAM_SIZE / (emit.hs->output_size * 4));
      /* convert from # of patches to draw count */
      subdraw_size *= ctx->patch_vertices;

      /* For gen8 tess_bo is sized for two draws, adjust subdraw size accordingly: */
      if (CHIP >= A8XX)
         subdraw_size /= 2;

      fd_pkt7(cs, CP_SET_SUBDRAW_SIZE, 1)
         .add(subdraw_size);

      ctx->batch->tessellation = true;
   }

   with_crb (cs, 3) {
      uint32_t index_start = is_indexed(DRAW) ? draws[0].index_bias : draws[0].start;
      if (ctx->last.dirty || (ctx->last.index_start != index_start)) {
         crb.add(A6XX_VFD_INDEX_OFFSET(index_start));
         ctx->last.index_start = index_start;
      }

      if (ctx->last.dirty || (ctx->last.instance_start != info->start_instance)) {
         crb.add(A6XX_VFD_INSTANCE_START_OFFSET(info->start_instance));
         ctx->last.instance_start = info->start_instance;
      }

      uint32_t restart_index =
         info->primitive_restart ? info->restart_index : 0xffffffff;
      if (ctx->last.dirty || (ctx->last.restart_index != restart_index)) {
         crb.add(PC_RESTART_INDEX(CHIP, restart_index));
         ctx->last.restart_index = restart_index;
      }
   }

   if (fd_perf_on())
      fd_perf_current.emit0 = fd_perf_us();
   if (emit.dirty_groups)
      fd6_emit_3d_state<PIPELINE, CHIP>(cs, &emit);
   mark("emit_3d_state");
   if (fd_perf_on())
      fd_perf_current.emit1 = fd_perf_us();

   /* All known firmware versions do not wait for WFI's with CP_DRAW_AUTO.
    * Plus, for the common case where the counter buffer is written by
    * vkCmdEndTransformFeedback, we need to wait for the CP_WAIT_MEM_WRITES to
    * complete which means we need a WAIT_FOR_ME anyway.
    *
    * Also, on some firmwares CP_DRAW_INDIRECT_MULTI waits for WFIs before
    * reading the draw parameters but after reading the count, so commands
    * that use indirect draw count need a WFM anyway.
    */
   if (DRAW == DRAW_INDIRECT_OP_XFB ||
       DRAW == DRAW_INDIRECT_OP_INDIRECT_COUNT_INDEXED ||
       DRAW == DRAW_INDIRECT_OP_INDIRECT_COUNT)
      ctx->batch->barrier |= FD6_WAIT_FOR_ME;

   /* Darwin on annibale: a draw that reads the framebuffer reads it through
    * UCHE.  Among primitives drawn with FLUSH_PER_OVERLAP the hardware sees
    * to it that they read what the ones before them wrote, but it knows
    * nothing of what was drawn before that mode was on: the first triangle
    * to read the framebuffer after a draw that did not, read (with GMEM)
    * pixels of another tile.  Seen on a642l with CoreAnimation, which draws
    * a label's shadow that way over icons drawn the ordinary way: the first
    * triangle of each such quad was wrong, the second right.  A CCU colour
    * flush before the draw mends it, and so does a UCHE invalidate alone;
    * the first such draw gets both, as a framebuffer barrier would give.
    * On a8xx (a830, annibale) the read also goes through CCHE: with only
    * those two, the first triangle still showed pixels of the other GMEM
    * bin, until CCHE was invalidated as well.
    */
   {
      const char *dump = getenv("ANNIBALE_DUMP_DRAWS");
      if (dump && dump[0] == '1') {
         static uint64_t seen_hashes[65536];
         const char *name =
            (emit.fs->shader && emit.fs->shader->nir &&
             emit.fs->shader->nir->info.name) ? emit.fs->shader->nir->info.name : "?";
         struct pipe_scissor_state *sc = fd_context_get_scissor(ctx);
         char key[176];
         snprintf(key, sizeof(key),
                  "%s fb%d sa%d c%u m%u n%u sc %u,%u-%u,%u pfb %ux%u cbufs %d",
                  name, (int)emit.fs->fb_read, (int)ctx->rasterizer->scissor,
                  (unsigned)draws[0].count,
                  (unsigned)info->mode, (unsigned)info->instance_count,
                  sc ? sc->minx : 0, sc ? sc->miny : 0,
                  sc ? sc->maxx : 0, sc ? sc->maxy : 0,
                  ctx->batch->framebuffer.width, ctx->batch->framebuffer.height,
                  ctx->batch->framebuffer.nr_cbufs);
         uint64_t h = 1469598103934665603ull;
         for (const char *p = key; *p; p++)
            h = (h ^ (unsigned char)*p) * 1099511628211ull;
         if (h == 0) h = 1;
         unsigned slot = (unsigned)(h & 65535);
         bool seen = false;
         for (unsigned probe = 0; probe < 64; probe++) {
            uint64_t v = seen_hashes[(slot + probe) & 65535];
            if (v == h) { seen = true; break; }
            if (v == 0) { seen_hashes[(slot + probe) & 65535] = h; break; }
         }
         if (!seen) {
            printf("annibale: draw %s\n", key);
            fflush(stdout);
         }
      }
   }

   {
      static int dumpall = -1;
      if (dumpall < 0) {
         const char *e = getenv("ANNIBALE_DUMP_ALL");
         dumpall = e && e[0] == '1';
      }
      if (dumpall && ctx->batch->framebuffer.width == 1320) {
         static uint64_t dcnt;
         const char *name =
            (emit.fs->shader && emit.fs->shader->nir &&
             emit.fs->shader->nir->info.name) ? emit.fs->shader->nir->info.name : "?";
         struct pipe_scissor_state *sc = fd_context_get_scissor(ctx);
         printf("annibale: draw %llu b%u %s fb%d sa%d c%u m%u n%u sc %u,%u-%u,%u dg %x fbf %d coh %d\n",
                (unsigned long long)++dcnt, ctx->batch->seqno, name,
                (int)emit.fs->fb_read, (int)ctx->rasterizer->scissor,
                (unsigned)draws[0].count, (unsigned)info->mode,
                (unsigned)info->instance_count,
                sc ? sc->minx : 0, sc ? sc->miny : 0,
                sc ? sc->maxx : 0, sc ? sc->maxy : 0,
                (unsigned)emit.dirty_groups,
                (int)emit.fs->fs.uses_fbfetch_output,
                (int)(ctx->blend && (ctx->blend->blend_coherent || emit.fs->fs.fbfetch_coherent)));
         fflush(stdout);
      }
   }

   {
      static int fbflush = -1;
      if (fbflush < 0) {
         const char *e = getenv("ANNIBALE_FBFLUSH");
         fbflush = e && e[0] == '1';
      }
      if (unlikely(emit.fs->fb_read) && (fbflush || !ctx->batch->prev_draw_read_fb)) {
         if (CHIP >= A8XX)
            ctx->batch->barrier |= FD6_FLUSH_CCU_COLOR | FD6_INVALIDATE_CACHE | FD6_INVALIDATE_CCHE;
         else if (fbflush)
            ctx->batch->barrier |= FD6_FLUSH_CCU_COLOR | FD6_INVALIDATE_CACHE;
         else
            ctx->batch->barrier |= FD6_FLUSH_CCU_COLOR;
      }
   }
   ctx->batch->prev_draw_read_fb = emit.fs->fb_read;

   {
      static int draw_wfi = -1;
      if (draw_wfi < 0) {
         const char *e = getenv("ANNIBALE_DRAW_WFI");
         draw_wfi = e && e[0] == '1';
      }
      if (draw_wfi)
         ctx->batch->barrier |= FD6_WAIT_FOR_IDLE | FD6_WAIT_FOR_ME;
   }

   fd6_barrier_flush<CHIP>(cs, ctx->batch);

   if (is_indirect(DRAW)) {
      assert(num_draws == 1);  /* only >1 for direct draws */
      if (DRAW == DRAW_INDIRECT_OP_XFB) {
         draw_emit_xfb(ctx, cs, &draw0, info, indirect);
      } else {
         const struct ir3_const_state *const_state = ir3_const_state(emit.vs);
         uint32_t dst_offset_dp =
            const_state->allocs.consts[IR3_CONST_ALLOC_DRIVER_PARAMS].offset_vec4;

         /* If unused, pass 0 for DST_OFF: */
         if (!ir3_const_can_upload(&const_state->allocs,
                                   IR3_CONST_ALLOC_DRIVER_PARAMS,
                                   emit.vs->constlen))
            dst_offset_dp = 0;

         draw_emit_indirect<DRAW>(cs, &draw0, info, indirect, index_offset, dst_offset_dp);
      }
   } else {
      if (!state_said) {
         struct fd_draw_stamp now = fd_draw_stamp_take();

         say_state();
         fd_draw_seg_say("state", &entry, &now);
         state_said = true;
      }
      {
         struct fd_draw_stamp began = fd_draw_stamp_take(), ended;

         draw_emit<DRAW>(cs, &draw0, info, &draws[0], index_offset);
         ended = fd_draw_stamp_take();
         fd_draw_seg_say("emit", &began, &ended);
      }

      if (unlikely(num_draws > 1)) {

         /*
          * Most state won't need to be re-emitted, other than xfb and
          * driver-params:
          */
         emit.dirty_groups = 0;

         if (emit.prog->num_driver_params)
            emit.dirty_groups |= BIT(FD6_GROUP_DRIVER_PARAMS);

         if (emit.prog->stream_output)
            emit.dirty_groups |= BIT(FD6_GROUP_SO);

         uint32_t last_index_start = ctx->last.index_start;

         for (unsigned i = 1; i < num_draws; i++) {
            flush_streamout<CHIP>(ctx, cs, &emit);

            fd6_vsc_update_sizes(ctx->batch, info, &draws[i]);

            uint32_t index_start = is_indexed(DRAW) ? draws[i].index_bias : draws[i].start;
            if (last_index_start != index_start) {
               fd_pkt4(cs, 1)
                  .add(A6XX_VFD_INDEX_OFFSET(index_start));
               last_index_start = index_start;
            }

            if (emit.dirty_groups) {
               emit.state.num_groups = 0;
               emit.draw = &draws[i];
               emit.draw_id = info->increment_draw_id ? i : 0;
               fd6_emit_3d_state<PIPELINE, CHIP>(cs, &emit);
            }

            assert(!index_offset); /* handled by util_draw_multi() */

            if (!state_said) {
               struct fd_draw_stamp now = fd_draw_stamp_take();

               say_state();
               fd_draw_seg_say("state", &entry, &now);
               state_said = true;
            }
            {
               struct fd_draw_stamp began = fd_draw_stamp_take(), ended;

               draw_emit<DRAW>(cs, &draw0, info, &draws[i], 0);
               ended = fd_draw_stamp_take();
               fd_draw_seg_say("emit", &began, &ended);
            }
         }

         ctx->last.index_start = last_index_start;
      }
   }

   if (fd_perf_on())
      fd_perf_current.draw = fd_perf_us();

   {
      struct fd_draw_stamp began = fd_draw_stamp_take(), ended;

      flush_streamout<CHIP>(ctx, cs, &emit);
      ended = fd_draw_stamp_take();
      fd_draw_seg_say("streamout", &began, &ended);
   }

   {
      struct fd_draw_stamp began = fd_draw_stamp_take(), ended;

      fd_context_all_clean(ctx);
      ended = fd_draw_stamp_take();
      fd_draw_seg_say("allclean", &began, &ended);
   }
}

template <chip CHIP, fd6_pipeline_type PIPELINE>
static void
fd6_draw_vbos(struct fd_context *ctx, const struct pipe_draw_info *info,
              unsigned drawid_offset,
              const struct pipe_draw_indirect_info *indirect,
              const struct pipe_draw_start_count_bias *draws,
              unsigned num_draws,
              unsigned index_offset)
   assert_dt
{
   /* The segment from fd_draw_vbo's entry to this function measured under 20 ms on every draw of a
    * round whose caller reported 667, 469 and 417 ms, so the time is in here: the dispatch below,
    * and then draw_vbos<> itself. Three points, taken only while the window is on. No binding count
    * is reachable at this level -- the groups are bound inside draw_vbos<> -- hence the 0. */
   uint64_t began = fd_perf_on() ? fd_perf_us() : 0;
   /* Taken one statement later: the dispatch is a branch on indirect and a template call, so `pre`
    * reads as 0 and its only job is to say so. */
   uint64_t dispatched = began != 0 ? fd_perf_us() : 0;

   /* Non-indirect case is where we are more likely to see a high draw rate: */
   if (likely(!indirect)) {
      if (info->index_size) {
         draw_vbos<CHIP, PIPELINE, DRAW_DIRECT_OP_INDEXED>(
               ctx, info, drawid_offset, NULL, draws, num_draws, index_offset);
      } else {
         draw_vbos<CHIP, PIPELINE, DRAW_DIRECT_OP_NORMAL>(
               ctx, info, drawid_offset, NULL, draws, num_draws, index_offset);
      }
   } else if (indirect->count_from_stream_output) {
      draw_vbos<CHIP, PIPELINE, DRAW_INDIRECT_OP_XFB>(
            ctx, info, drawid_offset, indirect, draws, num_draws, index_offset);
   } else if (indirect->indirect_draw_count && info->index_size) {
      draw_vbos<CHIP, PIPELINE, DRAW_INDIRECT_OP_INDIRECT_COUNT_INDEXED>(
            ctx, info, drawid_offset, indirect, draws, num_draws, index_offset);
   } else if (indirect->indirect_draw_count) {
      draw_vbos<CHIP, PIPELINE, DRAW_INDIRECT_OP_INDIRECT_COUNT>(
            ctx, info, drawid_offset, indirect, draws, num_draws, index_offset);
   } else if (info->index_size) {
      draw_vbos<CHIP, PIPELINE, DRAW_INDIRECT_OP_INDEXED>(
            ctx, info, drawid_offset, indirect, draws, num_draws, index_offset);
   } else {
      draw_vbos<CHIP, PIPELINE, DRAW_INDIRECT_OP_NORMAL>(
            ctx, info, drawid_offset, indirect, draws, num_draws, index_offset);
   }

   if (began != 0) {
      uint64_t ended = fd_perf_us();
      uint64_t pre = dispatched - began;
      uint64_t post = ended - dispatched;

      /* 50 ms of real microseconds, the same threshold as the lines around it. */
      if (pre > 50000 || post > 50000)
         printf("fd6 inner slow: pre %llu post %llu total %llu us (binds %u)\n",
                (unsigned long long)pre, (unsigned long long)post, (unsigned long long)(ended - began),
                0u);
   }
}

template <chip CHIP>
static void
fd6_update_draw(struct fd_context *ctx)
{
   const uint32_t gs_tess_stages = BIT(MESA_SHADER_TESS_CTRL) |
         BIT(MESA_SHADER_TESS_EVAL) | BIT(MESA_SHADER_GEOMETRY);

   if (ctx->bound_shader_stages & gs_tess_stages) {
      ctx->draw_vbos = fd6_draw_vbos<CHIP, HAS_TESS_GS>;
   } else {
      ctx->draw_vbos = fd6_draw_vbos<CHIP, NO_TESS_GS>;
   }
}

static bool
do_lrz_clear(struct fd_context *ctx, enum fd_buffer_mask buffers)
{
   struct pipe_framebuffer_state *pfb = &ctx->batch->framebuffer;

   if (!pfb->zsbuf.texture)
      return false;

   struct fd_resource *zsbuf = fd_resource(pfb->zsbuf.texture);

   return (buffers & FD_BUFFER_DEPTH) && zsbuf->lrz;
}

static bool
fd6_clear(struct fd_context *ctx, enum fd_buffer_mask buffers,
          const union pipe_color_union *color, double depth,
          unsigned stencil) assert_dt
{
   struct pipe_framebuffer_state *pfb = &ctx->batch->framebuffer;
   struct fd_batch_subpass *subpass = ctx->batch->subpass;
   unsigned color_buffers = buffers >> 2;
   bool cleared_with_blitter = false;
   bool lrz_clear = do_lrz_clear(ctx, buffers);

   if (pfb->samples > 1) {
      /* we need to do multisample clear on 3d pipe, so fallback to u_blitter.
       * But we do this ourselves so that we can still benefit from LRZ, as
       * normally zfunc==ALWAYS would invalidate LRZ.  So we want to mark the
       * LRZ state as valid *after* the fallback clear.
       */
      fd_blitter_clear(&ctx->base, (unsigned)buffers, color, depth, stencil);
      cleared_with_blitter = true;
   }

   /* If we are clearing after draws, split out a new subpass:
    */
   if (subpass->num_draws > 0) {
      /* If we won't be able to do any fast-clears, avoid pointlessly
       * splitting out a new subpass:
       */
      if (pfb->samples > 1 && !lrz_clear)
         return true;

      subpass = fd_batch_create_subpass(ctx->batch);
      if (!subpass) {
         if (!cleared_with_blitter)
            fd_blitter_clear(&ctx->base, (unsigned)buffers, color, depth,
                             stencil);
         return true;
      }

      /* If doing an LRZ clear, replace the existing LRZ buffer with a
       * freshly allocated one so that we have valid LRZ state for the
       * new pass.  Otherwise unconditional writes to the depth buffer
       * would cause LRZ state to be invalid.
       */
      if (lrz_clear) {
         struct fd_resource *zsbuf = fd_resource(pfb->zsbuf.texture);
         struct fd_bo *lrz = fd_bo_new(ctx->screen->dev, fd_bo_size(zsbuf->lrz),
                                       FD_BO_NOMAP, "lrz");

         if (lrz) {
            fd_bo_del(subpass->lrz);
            subpass->lrz = lrz;
            fd_bo_del(zsbuf->lrz);
            zsbuf->lrz = fd_bo_ref(subpass->lrz);
         } else {
            lrz_clear = false;
         }
      }
   }

   if (lrz_clear) {
      struct fd_resource *zsbuf = fd_resource(pfb->zsbuf.texture);

      zsbuf->lrz_valid = true;
      zsbuf->lrz_direction = FD_LRZ_UNKNOWN;
      subpass->clear_depth = depth;
      subpass->fast_cleared |= FD_BUFFER_LRZ;

      STATIC_ASSERT((FD_BUFFER_LRZ & FD_BUFFER_ALL) == 0);
   }

   /* We've already done the fallback 3d clear: */
   if (pfb->samples > 1)
      return true;

   u_foreach_bit (i, color_buffers)
      subpass->clear_color[i] = *color;
   if (buffers & FD_BUFFER_DEPTH)
      subpass->clear_depth = depth;
   if (buffers & FD_BUFFER_STENCIL)
      subpass->clear_stencil = stencil;

   subpass->fast_cleared |= buffers;

   return true;
}

template <chip CHIP>
void
fd6_draw_init(struct pipe_context *pctx)
   disable_thread_safety_analysis
{
   struct fd_context *ctx = fd_context(pctx);
   ctx->clear = fd6_clear;
   ctx->update_draw = fd6_update_draw<CHIP>;
   fd6_update_draw<CHIP>(ctx);
}
FD_GENX(fd6_draw_init);
