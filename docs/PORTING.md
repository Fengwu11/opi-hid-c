# 将 KVM 接入新的 Linux 平台

库使用 C11 和 POSIX 线程。厂商 SDK 仅由平台文件引入。可以直接编译自有的 port.mk，也可以在初始化时注册已有的 C 接口。一个进程管理一个 KVM 实例。

## 先选最短路径

| 需求 | 命令 | 使用条件 |
| --- | --- | --- |
| Orange Pi 5 Plus | `make BOARD=orangepi5plus web` | 等同原有 opi5 默认板级配置。找到开发头文件时自动选择硬件编码 |
| 通用 Linux UVC 预览 | `make PORT=generic HDMI=0 USB=0 web` | 标准 V4L2 MJPEG 设备，启动时指定 KVM_UVC |
| 通用 Linux 原始视频输入 | `make PORT=generic web` | 显式指定 KVM_HDMI 设备，支持 DV_TIMINGS 和 V4L2 多平面采集接口的单内存平面。使用软件 JPEG |
| 只生成核心静态库 | `make PORT=generic HTTP=0 HDMI=0 UVC=0 USB=0 modules` | 输出 build/libkvm.a，业务自行注册输入和 HID |
| 独立 UVC 取流 | `make PORT=generic HDMI=0 USB=0 HTTP=0 embed` | 运行 `./build/embed /dev/videoN`，收到 10 帧后退出。用实际节点替换 videoN |
| 无硬件接口测试 | `make PORT_MK=tests/mock/port.mk test-hal` | 不需要 V4L2、CivetWeb、libjpeg 或芯片 SDK。模拟包只用于检查传递与释放，无法解码成画面 |

`make` 保持原命令行工具构建行为。构建网页请显式加 web。切换编译器、ABI 或消毒器参数前运行 `make clean`。避免并发运行针对不同平台的 make 进程，它们共用 build 目录。

## 从外部注册新平台

以 [tests/mock](../tests/mock/) 为最小示例。在自己的代码库里创建 port.mk，路径可以是绝对路径。下例由平台自己提供原始采集、编码器与 USB，关闭内置 UVC、软件 JPEG 和网页。

```makefile
MY_DIR := $(dir $(lastword $(MAKEFILE_LIST)))
HDMI := 1
UVC := 0
USB := 1
HTTP := 0
HAS_AVC := 1
SW_JPEG := 0
RAW_SRC := $(MY_DIR)input.c
RAW_OBJS :=
CODECS_SRC := $(MY_DIR)codecs.c
USB_SRC := $(MY_DIR)usb.c
USB_OBJS :=
PORT_CPPFLAGS := -I$(MY_DIR)include
# 按实际 SDK 设置 CODEC_OBJS、CODEC_LIBS 和 PORT_LIBS。
```

```sh
make PORT_MK=/project/my_board/port.mk modules
```

静态库不打包第三方库。业务链接时将应用目标文件放在 build/libkvm.a 之前，SDK、libjpeg、线程库等依赖放在其后。编译器通过 CC、AR 指定。自定义目标的依赖及编译规则也写入 port.mk。默认选项见 [platform/ports.mk](../platform/ports.mk)。

## 接口和所有权

| 文件 | 适配工作 |
| --- | --- |
| [include/hal/video_input.h](../include/hal/video_input.h) | RAW_SRC 定义 kvm_raw_input。open 返回格式和上下文。read 成功返回 1，超时返回 0，丢失信号或格式变化返回负值。等待须有界，便于退出。 |
| [include/hal/video_frame.h](../include/hal/video_frame.h) | 帧包含布局、最多四个平面、单调微秒时间戳和可选平台句柄。data 指向第一字节，offset 只针对 dma_fd。未使用的有效平面文件描述符设为 -1。 |
| [include/kvm_encoder.h](../include/kvm_encoder.h) | CODECS_SRC 定义 video_backend。用 software、jpeg、avc 注册可用的编码器。没有对应实现时置空。H264 编译开关与 HAS_AVC 组合，运行时还要有 avc 回调表。 |
| [include/hal/video_convert.h](../include/hal/video_convert.h) | 编码适配器在需要时调用 converter。转换输出也要归还。两路共用一次转换可实现 pair_frame。 |
| [include/hal/usb_hid.h](../include/hal/usb_hid.h) | USB_SRC 定义 kvm_usb。open 填充 kvm_hid 报告发送回调，失败返回正 errno。报告发送回调成功返回 0，失败返回负 errno。 |
| [include/hal/http.h](../include/hal/http.h) | 自备服务器可直接调用 JSON 分发和 WebSocket 会话接口。HTTP 适配层负责认证、Host 与 Origin 校验、请求体限制及路由。写请求须通过会话校验。 |
| [include/kvm_platform.h](../include/kvm_platform.h) | PLATFORM_SRC 定义 platform_init。可复用 platform/linux.c 或在业务侧创建 kvm_platform。板级 EDID 回调与 USB 设备节点自行配置。 |

同一帧的释放权只属于一个调用者。驱动 read 后，原始帧由采集线程在同步编码结束后调用 frame_release。异步驱动在 submit 返回前必须保留独立的 SDK 引用或完成复制。不要把栈上的 video_frame 地址存到后台线程。V4L2 适配器归还帧时重新排队。

编码器实现 open 或 start、stop 和以下一种数据接口。

- encode_frame 接收完整的帧，输出借用到下一次编码或关闭。旧 encode 适用于可由 CPU 访问的连续内存。
- submit 成功返回 0。receive 返回 1 表示收到一个压缩包，0 表示尚在缓冲，负值表示失败。当前调度器每次提交后等待一个结果，传入 100 毫秒超时。上一次包在下一次提交前或关闭时释放。需要复杂重排的 SDK 在适配器内管理队列。
- pair_frame 同步生成 JPEG 与 H.264，两个输出各自有效到对应编码器的下一次调用。参考 [Rockchip 实现](../platform/rockchip/)。保留原有单平面 pair 兼容路径。

JPEG 为完整 JPEG 图像。H.264 使用 Annex B，IDR 包应携带 SPS 和 PPS，按播放顺序输出，不使用 B 帧。支持 H.264 的新平台需在 port.mk 声明 HAS_AVC=1，并提供可用的 avc 实现。可用 H264=0 裁剪。通用版默认只提供软件 JPEG，UVC 已编码 MJPEG 直接透传。

## 嵌入其他业务

参见 [examples/embed.c](../examples/embed.c)。先用 platform_init 生成默认注册表，或自行填写 kvm_platform。调用 kvm_register_input 按优先级从高到低注册，优先级相同时保持注册顺序。当前网页沿用两个逻辑角色 SOURCE_HDMI 和 SOURCE_UVC，分别用于主输入与采集卡。新增芯片无需新增角色。若使用已有压缩图像，可直接实现 capture.h 中的 video_source。

1. 调用 kvm_init、kvm_start。注册的指针和路径须在整个运行期有效。settings_path 为空时只在内存中应用配置。
2. 业务调用 stream_open 订阅。发送回调在推流线程运行，帧数据只在回调期间有效。连接所属线程调用 stream_ack 归还发送额度，默认窗口为三帧。可选用 kvm_run 运行自带服务。自备事件循环需定期调用 console_tick。
3. 退出时先关闭 WebSocket 和全部订阅，再调用 kvm_stop。不要从发送回调里等待同一线程退出。

自备 HTTP 库可以使用 HTTP=0 链接静态库，或提供 kvm_http 并在 port.mk 指定 HTTP_OBJS、HTTP_LIBS。协议层位于 services/，CivetWeb 在 web/。保留 /api/capabilities 的 mpp、/api/stats 的 rga 和 /api/info 的 civetweb 等历史字段以兼容旧页面。前两者分别对应硬件 JPEG 能力和转换计数。网页硬件标签由 CODEC_LABEL 设置。

## 版本迁移与验证

公共 C 结构已改变，使用旧版静态库的调用者应重新编译。kvm_caps 的 mpp 成员改名为 accelerated，平台输入表用 kvm_register_input 填充。原来的 make web-start、web-stop、web-status 和网页协议仍可使用。其他芯片的 USB Gadget 描述符、设备树、SDK 及设备权限由所在平台准备。只有 Orange Pi 5 Plus 的板级启动目标会自动接管其专用 HID 配置。

推荐先执行无硬件测试，再验证实际 SDK 输出。Rockchip 硬件测试可执行 `make test-jpeg test-h264 test-pair`，通用回归执行 `make test test-config test-video test-stats`。内置平台为 generic 与 rockchip，其他芯片尚需提供具体驱动。
