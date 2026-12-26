#!/system/bin/sh
mkdir -p /data/local/tmp/mars-stock
cp /sys/firmware/fdt /data/local/tmp/mars.dtb
for p in xbl_b xbl_config_b dtbo_b vendor_boot_b imagefv_b bluetooth_a dsp_a modem_a; do
  cp /dev/block/by-name/$p /data/local/tmp/mars-stock/$p.img
done
chmod -R 644 /data/local/tmp/mars-stock /data/local/tmp/mars.dtb
ls -l /data/local/tmp/mars-stock /data/local/tmp/mars.dtb
