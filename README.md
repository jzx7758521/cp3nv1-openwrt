# CP3NV1 OpenWrt（酷派大观3 / UMS9620 / T760）

把 OpenWrt 跑到酷派大观3上，**保留屏幕**（不做无头），信息屏用原厂 `sprd-drm` 直接画。

## 为什么是这套方案

参考 `Ximingyue200/t760-xiaoniu-port`（T760 无头方案，拆掉 display/touch/camera）和
`6Leokk/zte7552n` + `6Leokk/changxing60-linux`（T760 完整实现，480×854 MIPI 自绘状态页）。

本机（CP3NV1）和 7552N 一样是 T760/UMS9620 + A/B + GKI vendor_boot，但**没有独立 vendor_dlkm 分区**：
163 个 vendor 模块全在 `vendor_boot` 的 ramdisk 里（`lib/modules/5.4.210-android12-9-g5ba7e78de5c6/*.ko`），
显示链就是其中的 `sprd-drm.ko` + `sprd-gsp.ko` + `mipi_driver.ko` + `pwm-sprd.ko`。

所以本仓库的做法是：

1. **内核不自己编**：直接用原厂 GKI `5.4.210-android12-9-g5ba7e78de5c6`（boot_a.img 里那 38 MB）。
   自编内核要复刻一整棵 Unisoc 5.4 树，先不冒这个风险；而 vendor 模块的 vermagic 只有配原厂内核才成立。
2. **rootfs 用 OpenWrt 官方 armsr/armv8**（aarch64 通用 rootfs），塞进 initramfs。
3. **不动分区、不写 super**：整块 boot.img 直刷 `boot_a`（备份留着，一条命令回滚）。
   走 7552N 那套“b 槽常驻 + `misc` 切槽”也可以，但本机 `misc` 里的 `bootloader_control` 是 Unisoc 私有布局，
   要单独验证 CRC 语义，先按最稳的直刷路线跑通。

## 信息屏

原厂信息屏服务是 Android 侧的（依赖 SurfaceFlinger / HWC），搬进 OpenWrt 等于搬半个 Android 图形栈，不现实。
这里走等价路线：原厂内核的 `sprd-drm` 会给出 framebuffer，`status/screen_status.c` 直接往 `/dev/fb0` 画
（顶栏 + uptime + IP + 电量 + 启动日志 + 心跳），排版按原厂信息屏的风格复刻，触摸不开、背光由面板默认状态接管。

## 目录

```
.github/workflows/build.yml    CI：拉输入 → 组 initramfs → 打 boot.img → 出 release
scripts/build_ramdisk.sh       重启盘：OpenWrt rootfs + 原厂模块 + overlay → cpio.gz
scripts/repack_boot.py         用原厂 kernel + 我们的 ramdisk 打 boot.img（header v4，64 MiB）
status/screen_status.c         信息屏状态页（fbdev 直写，静态链接）
status/gen_font.py             生成 8x16 位图字体（DejaVuSansMono）
overlay/                      initramfs 覆盖层：/init、模块加载、状态页服务
```

## 构建

CI 需要两份输入（体积大，没进仓库）：原厂 kernel、原厂模块 tar.gz，URL 写在 workflow 的 `env` 里。
推一次 main 或手动 `workflow_dispatch` 就会产出 `boot_openwrt.img`（64 MiB）并挂到 release。

本地手工跑同一套：

```bash
bash scripts/build_ramdisk.sh          # 需要 aarch64-linux-gnu-gcc、depmod、cpio
python3 scripts/repack_boot.py --kernel kernel.bin --ramdisk ramdisk.cpio.gz --out boot_openwrt.img
```

## 刷机（BROM 直写，fastboot 是假 OKAY）

```bat
spd_dump --wait 300 exec_addr 0x65012f48 fdl fdl1-dl.bin 0x65000800 fdl fdl2-dl.bin 0xb4fffe00 exec e boot_a w boot_a boot_openwrt.img reset
```

回滚就是同一条命令把 `bk_all\boot_a.bin` 写回去（原厂 boot_a 64 MiB，SHA256 见 `docs/PORTING-NOTES.md`）。

## 待办

- 首刷要验证：DRM 是否出 `/dev/fb0`（`sprd-drm` 的 fbdev 选项在 GKI 里是否开）、面板是否点亮、状态页排版比例。
- 网络：本版靠 USB gadget / 串口；Wi-Fi 驱动不在 vendor 模块集里，后续再啖。
- 信息屏若要更贴近原厂观感，需要从 `super` 里抽出原厂信息屏的资源（图标/字体）。
