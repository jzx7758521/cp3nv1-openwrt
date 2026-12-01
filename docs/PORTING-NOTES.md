# 移植笔记（CP3NV1 / 有屏路线）

## 设备事实（来自本机分区转储）

| 项 | 值 |
| --- | --- |
| 平台 | UMS9620 / T760，`ro.board.platform=ums9620`，`ro.boot.hardware=agn2262SG` |
| 屏 | 1080×2408 主屏（MIPI DSI），触摸 IC 在该机模块集里有 nvt_nt36xxx / focaltech_ft8756 / chipone-tddi-icnl9916 三种候选 |
| 存储 | UFS，72 个分区，A/B，super 8 GiB，boot 64 MiB，vendor_boot 100 MiB |
| 引导 | 已解锁（verifiedbootstate=orange），`fastboot flash` 假 OKAY，只能 BROM 直写 |
| boot_a.img | 67,108,864 B，SHA256 `0202F63AD2C4E581C85B0EBD2D13A882CCACC704EB5EC496218878BC1FFA4A9B` |
| boot 头 | magic `ANDROID!`，header v4，page 4096，header_size 1584，os_version 436207993，cmdline 空 |
| kernel | 38,375,936 B，`Linux version 5.4.210-android12-9-g5ba7e78de5c6`，clang 12.0.5，前 4 字节 `4d 5a 00 91`（EFI stub） |
| boot ramdisk | 1,471,233 B（gzip） |
| vendor_boot_a | 104,857,600 B，hv4，page 4096，vendor_ramdisk 27,441,087 B（LZ4 legacy），解压 59,635,456 B / 684 条目，dtb 159,531 B @ `0x1f00000` |
| vendor 模块 | 163 个 `.ko`（17,704,840 B），路径 `lib/modules/5.4.210-android12-9-g5ba7e78de5c6/`，**全在 vendor_boot ramdisk 里，没有独立 vendor_dlkm 分区** |
| misc.img | 1,048,576 B，`bootloader_control` 在偏移 2048：`_a` + 私有 magic + `version=1 / nb_slot=2` + crc（布局待单独验证） |

## 显示链（都在 vendor 模块集里）

```
sprd-dma → virt-dma → sprd-ion → unisoc-iommu → sprd-gsp
  → mipi_driver / sprd_mipi → pwm-sprd（背光） → sprd-drm（/dev/dri/card0 + fbdev）
```

原厂 Android 的信息屏是 SurfaceFlinger + HWC 之上的服务，OpenWrt 里没有这套。
所以信息屏改为：`sprd-drm` 出的 framebuffer（`/dev/fb0`）+ 自绘状态页，排版照原厂风格。

首刷必须确认的两点：

1. `modprobe sprd-drm` 之后是否出现 `/dev/fb0`（GKI 的 `CONFIG_DRM_FBDEV_EMULATION` 是否编进）；
   没有的话改用 DRM dumb buffer + `atomic` 提交（下一步工作）。
2. 面板初始化是否依赖 `dtb` 里的 panel 节点 + `sprd_mipi` 的时序表（dtb 来自 vendor_boot_b，必须保留原厂那份）。

## 参考实现要点（6Leokk/zte7552n + changxing60-linux，同为 T760）

- 不重分区：Linux 常驻 A/B 空闲槽；靠 `misc` 偏移 2048 的 32 B `bootloader_control` 决定下次启动，
  OpenWrt 起来 ~70 s 后重新 arm 目标槽（tries=2），失败两次自动回 Android。
- 内核 5.4.254 自建（生产）+ 6.18（实验）；rootfs 覆盖层 + 6 个 LuCI 面板（network/USB/SMS/voice/forwarding/boot target），
  每项 rpcd ucode 服务带回读校验。
- 信息屏 480×854 MIPI：双缓冲、电源键控背光、触摸故意关闭、Wi-Fi 二维码 + 地址 + 实时速率。
- 已知坑：SIPA 概率性 wedge（有 watcher 自愈）；5G NSA/LTE 双栈靠 `sipa_v3/sipc/modem_loader/mailbox/trusty` 一组模块。

## 与参考方案的差异（本机为什么简化）

1. 不自己编内核 → 省掉整棵 Unisoc 5.4 树的移植；代价是内核里没有 OpenWrt 想要的额外驱动（如 vlan/bridge 之外的东西都够用）。
2. 不走 b 槽常驻 → `misc` 私有布局未验证前，直刷 boot_a + 备份回滚更可控。
3. 模块不放 vendor_dlkm → 本机没这个分区，模块直接打进 initramfs（4.5 MB gzip），开机 `modprobe` 即用。
