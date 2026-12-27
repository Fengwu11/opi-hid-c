# opi-hid-c · Orange Pi 5 Plus 网页 KVM

通过浏览器查看 HDMI IN 或 UVC 采集画面，并使用 USB HID 控制被连接设备的键盘和鼠标。支持 MJPEG 与 H.264。本工程使用 C11 和 Make，编译、切换 USB 模式、发送 HID 报告和测试均不依赖 Python。已适配 Orange Pi 5 Plus 的原厂 Jammy 5.10.160-rockchip-rk3588 系统。

## 平台移植

参见 [HAL 移植指南](docs/PORTING.md)、[无硬件测试平台](tests/mock/port.mk) 和 [独立 C 调用示例](examples/embed.c)。如使用原有香橙派配置，运行 make web 即可。新平台可以通过 PORT_MK 在工程外提供实现。

## 网页控制台

在浏览器输入板卡的局域网地址，例如 `http://192.168.1.100/`。实际地址以板上 `ip -br -4 addr` 为准。默认监听所有 IPv4 网卡的 80 端口，使用网卡本身的 IP 访问，无需电脑转发。默认关闭密码登录。直连私有 IPv4 子网（含同网段的虚拟网络）内的设备均可查看画面、控制键鼠、修改设置。HTTP 与 WebSocket 数据未加密。只在可信网络使用，勿做公网端口映射。

1. 将被控机 HDMI OUT 直连板载 HDMI IN，或接到 MS2109S 再经 USB 接入主机口。两种方案可单独使用。香橙派 Type-C 数据口接同一台被控机，使用独立电源。
2. 使用普通用户登录香橙派，在工程根目录执行 `make web-start`。已部署的板子可直接使用。运行期间服务独占两个 HID 节点，单独测试 hidtest 前先执行 `make web-stop`。
3. 直接打开主页即可，默认 KVM_AUTH=0，不读取或新建密码摘要。旧摘要保留。浏览器首次加载主页时自动获取会话 Cookie。会话和同源检查不能阻止同网段其他人自行打开主页。
4. 点击视频画面即可接管键鼠，第一次点击也会传到目标。按 Ctrl + Alt、移出有效画面或切出窗口可释放控制。Esc 发送给目标机，全屏时浏览器也可能截获 Esc。右上角可切换原始尺寸和全屏。输入按物理键传送，中文输入法和布局由目标设备处理。
5. `make web-status` 查看服务。修改代码或页面后，执行 `make web-stop && make web-start` 并刷新网页。若 Type-C 拔插后设备节点重建，按上述步骤重开服务以更新句柄及权限。需要还原 ADB 时，在停止服务后执行 `sudo ./build/hidctl stop`。

服务为临时 systemd 系统单元，以启动用户运行，仅赋予绑定低端口的 CAP_NET_BIND_SERVICE。退出 SSH 后服务继续运行。板子重启后需再次执行 `make web-start`。节点权限仅为当前用户添加写入 ACL，web-stop 会清理本次添加的写权限。自定义端口可执行 `make web-start KVM_PORT=8080` 并在地址后带端口。

## 设备设置和配置 API

点网页右上角的 **设置**。保存后会更新本机配置，视频参数变化时会短暂重建采集管线。切换 HDMI 首选刷新率会触发信号重新协商，实际刷新率由信号源选择。固定输入源在断线后只等待该设备，选择“自动”可恢复 HDMI 优先和 UVC 回退。USB 开关限制所有连接的输入报告，不会拔除目标机上的 USB 设备。两项都关时只可观看。**恢复默认** 先更新表单，点击 **保存并应用** 后才写入。

| 方法和路径 | 返回或操作 |
| --- | --- |
| GET /api/info | HTTP 监听地址、密码开关和 CivetWeb 版本 |
| GET /api/capabilities | 编译支持的输入、编码、USB 和 EDID 功能，以及板上检测到的 HDMI 和 UVC 节点 |
| GET /api/config | 当前配置 |
| GET /api/defaults | 当前编译组合的默认值 |
| POST /api/config | 修改一个或多个字段，成功返回完整生效配置 |
| GET /api/video/status | 所选源、活跃源和默认编码 |
| GET /api/usb/status | UDC 连接状态和键鼠开关 |
| GET /api/stats | 实时统计 |

默认路径为 `~/.config/opi-kvm/settings.json`，与编译目录分开。首次应用后写入权限为 600 的文件。可在启动时通过 KVM_CONFIG 指向已有目录下的另一个文件。程序启动先加载平台默认值和保存值，再处理明确指定的环境变量。保存后会写入当时的有效配置。未通过校验的本地配置会触发默认值回退。HTTP 端口和登录策略只作为启动参数，网页无法修改。

当前板卡的默认配置如下。

```json
{
  "video": {
    "source": "auto", "codec": "mjpeg", "fps": 120,
    "jpeg_quality": 82, "h264_fps": 60, "h264_bitrate": 16000000
  },
  "hdmi": { "refresh": 120 },
  "usb": { "keyboard": true, "mouse": true }
}
```

输入源可选 auto、hdmi、uvc。默认编码可选 mjpeg、h264。显式 URL 参数 `?codec=mjpeg` 或 `?codec=h264` 仅覆盖本页的显示方式，使用根地址可跟随保存的默认值。仅 UVC 时使用 MJPEG。fps 为 HDMI 的 MJPEG 帧率上限 1–120，JPEG 画质范围 30–95，H.264 帧率 1–120，码率使用每秒比特，允许 1–80 Mbps 的整数 Mbps。HDMI 刷新率支持 60 和 120，未启用 EDID 的平台固定为 0。

写接口要求先获取首页的会话 Cookie，使用同源 Origin、Content-Type 为 application/json 的 POST 请求，正文不超过 2048 字节。仅支持上表固定架构中的 ASCII 键名、枚举、无符号十进制整数和布尔值。拒绝重复字段、未知字段和不支持的组合。配置错误返回 400，来源或会话不匹配返回 403，应用失败返回 500。成功表示参数已应用，输入信号是否恢复请查询视频状态。

`config/config.c` 管理默认值及能力约束，`config/json.c` 处理固定结构 JSON，`config/store.c` 通过私有临时文件和同目录重命名保存。需要迁移至 Flash 时可以替换存储实现。运行时协调在 `src/runtime.c`，HTTP 适配在 `web/api.c`，表单在 `web/settings.*`。可运行 `make test-config test-video test-stats` 做配置解析、存储、输入和统计测试。

## 按需编码与实时统计

出厂默认使用 MJPEG。打开右上角的 **设置**，在 HDMI 编码栏选择默认编码，调整上限后点 **保存并应用**。**统计** 只展示数据。也可以在主页地址后加 `?codec=h264` 或 `?codec=mjpeg`，临时指定当前页面的编码。选择 MJPEG 时显示帧率上限与 JPEG 画质，选择 H.264 时显示帧率上限与目标码率。两者分别保存，普通提交只更新所选编码的参数。建议用近期的 Chrome 或 Edge。浏览器需支持 MSE、H.264 解码和 requestVideoFrameCallback。浏览器不支持、通道断开或前台约 5.5 秒未绘出有效画面时，默认回到 MJPEG。切换编码会释放原控制会话，点击新画面可重新接管。

### 统计口径

* `GET /api/stats` 遵循与主页相同的局域网访问限制。面板打开时每秒请求一次。计数在板上按单调时钟分桶，统计最近 10 个已结束的 100 毫秒区间。多个读取者互不清零。启动首秒数据可能偏低。
* `hdmi` 和 `uvc` 记录各自驱动取帧成功次数。采集 FPS 取决于工作线程处理进度，与 HDMI 输入时序的 Hz 分开看。原始帧的 mbps 为采集字节率。发布 FPS 为主 MJPEG 流，含 UVC 直通。
* `jpeg`、`sw`、`avc` 分别统计 MPP JPEG、软件 JPEG 和 MPP H.264 输出。mbps 按每秒一百万比特计。ms 为单帧平均编码耗时，convertMs 为编码前的格式转换耗时，包含可能发生的中间复制。UVC 直接传 JPEG，板端编码耗时留空。
* `tx` 统计所有 /video 和 /h264 连接成功写入的二进制有效载荷，不含协议头及旧 /console。viewers 是这两类连接数之和。sourceChanges 计入首次选源和信号丢失。
* 本页统计按浏览器实际采样间隔计算。JPEG 排队丢弃只计被较新帧替换的待解码帧。RTT 用 /control 的 T 消息往返测量，包含事件循环和传输耗时，不能用来推算屏幕端到端延迟。H.264 直接在 video 元素播放，按来帧速度与缓冲量自动微调播放速度。顶栏 FPS 取浏览器总帧数减去丢帧数后的每秒增量，接口不可用时使用送交合成帧数。统计面板分别列出送交合成的帧数、主线程视频回调次数和浏览器报告丢帧。它们都不能直接测量显示器刷新次数。

### 构建和移植

| 模块 | 接口与用途 |
| --- | --- |
| include/kvm_stats.h、src/kvm_stats.c | 独立的 C 统计接口。业务调用 stats_snapshot 获取快照，不依赖 HTTP、USB 或 MPP。 |
| include/kvm_platform.h、platform/linux.c | 提供输入设备、探测函数、EDID、USB 设备和配置路径。程序入口只负责启动、停止及信号处理。 |
| config/startup.c、src/runtime.c | 前者按默认值、配置文件和启动参数的顺序读取配置。后者串行应用更改并在失败时回滚。 |
| include/kvm_encoder.h、platform/*/codecs.c | 编码接口和像素格式独立于 Linux 头文件。后端表指定软件 JPEG、硬件 JPEG、H.264 和可选双路编码函数。原有 video/encoder.h、jpeg_codec.h 保留兼容。 |
| include/kvm_stream.h、src/stream.c | 每个观看端对应一个推流线程，负责订阅、发送窗口、画面标识和退出清理。回调传递视频源信息及二进制帧。 |
| video/pipeline.c | 根据 MJPEG 和 H.264 的订阅分别开关编码器和限帧。双路同帧调用共享格式转换，H.264 失败时可独立重试。 |
| include/avc_stream.h、src/avc_stream.c | 独立的 Annex B 顺序队列，最多保留 16 帧。新订阅或队列溢出等待包含 SPS、PPS 的 IDR，调用者释放返回的副本。 |
| include/kvm_http.h、web/ | http_run 为服务入口。server.c 处理网页，access.c 校验访问，api.c 和 metrics.c 处理 API 与统计，transport.c 适配 WebSocket。 |
| web/avc.js、web/stats.js | 浏览器分片封装、播放和统计。构建时合并到 build/index.html，无需额外网络资源。 |

开启 HDMI 和 Rockchip MPP 时默认编入 H.264。默认上限为 60 FPS，可设 1–120 FPS。H.264 的目标帧率取 HDMI 输入刷新率与 h264_fps 的较小值，独立于 MJPEG 的 fps。码率默认 16 Mbps，允许 1–80 Mbps。High Profile、无 B 帧，编码级别按帧尺寸、每秒宏块数和码率选择。1080p120 使用 Level 5.1，浏览器使用 MSE 播放 fMP4。UVC 直接传输采集卡输出的 MJPEG。

网页服务按前台订阅工作。同一编码格式的多个页面使用同一编码器。HDMI 没有观众时继续检测信号和采集，不做 RGA 转换或压缩。只有一种格式时仅启动对应编码器。若两个硬件编码器在同一帧都需要输出，RGA 只转换一次 BGR/RGB 到 NV12，两路 MPP 并行读取同一块 DMA 缓冲区，两者都完成后才允许复用。软件 JPEG 路径直接使用原始输入。后台页面暂停订阅，返回前台后 H.264 等待携带参数集的关键帧。

GET /api/stats 的 rga.fps 是每秒实际转换次数，rga.ms 是单次平均耗时。双路共享时 jpeg 和 avc 的 convertMs 包含同一次转换，不能相加。viewers 统计已连接页面，可能包括后台暂停的页面。没有 JPEG 观众时，HDMI 仍能通过 CAPTURE_ALIVE 保持选源状态和键鼠会话校验。静态库默认保持原有连续 JPEG 行为，业务可在启动前调用 capture_on_demand(1)，按需配对调用 capture_jpeg_subscribe(+1/-1) 和 avc_subscribe(+1/-1)。

```sh
make test-stats
make test-h264
ffmpeg -v error -xerror -r 60 -i build/pattern.h264 -f null -
make test-pair
ffmpeg -v error -xerror -r 120 -i build/pair.h264 -f null -
ffmpeg -v error -xerror -f mjpeg -i build/pair.mjpg -f null -
make web-stop && make web-start KVM_H264_FPS=30 KVM_H264_MBPS=8
make web-stop && make web-start H264=0
make web-stop && make web-start
```

以上启动命令为不同选项，按需选择一条。test-h264 需支持 MPP 和 RGA 的板卡，使用合成条纹生成 125 帧并检查关键帧恢复，不读取目标电脑画面。FFmpeg 仅用于独立解码验证。通用 UVC 板可用 `make web BOARD=generic HDMI=0 USB=0`。不编入 HTTP 的业务可通过 `make modules HTTP=0` 构建静态库。

## 输入源选择与移植

默认自动模式按输入列表顺序选择。HDMI IN 先尝试锁定并生成 JPEG，缺少硬件、没有锁定、格式不支持、打开失败或约 1.2 秒无有效帧时改用 UVC。有信号的 HDMI IN 恢复时，在拿到第一帧后自动切回，并关闭备用流。失败输入约每 2 秒重试。两路均无数据时网页等待，切源后需重新点击画面接管。网页顶栏显示实际来源、分辨率和浏览器解码帧率。

自动切换只选择视频，USB 键鼠始终接到同一台被控机。请保证两路视频来自同一台设备，或先确认 USB 接线再操作。单条 HDMI 线从直连口拔下后，需要接入采集卡才能在 UVC 端看到桌面。MS2109S 无 HDMI 输入时也可输出黑帧。笔记本休眠时请先唤醒。

本次板上原厂镜像已在 /boot/orangepiEnv.txt 的 overlays 行末添加 hdmirx 并重启。原文件备份为 /boot/orangepiEnv.txt.pre-kvm-hdmirx。若要撤回，仅移除 hdmirx 一项并重启。其他平台先检查厂商设备树和驱动。用 `v4l2-ctl --list-devices` 确认节点，使用 `journalctl -b -u opi-kvm.service -n 30` 查看选源日志。

### 1080p120 与恢复 60 Hz

本机默认 `make web-start` 使用 1080p120 首选模式。电脑可继续选择 60 Hz。程序根据实测输入时序自动设置硬件编码帧率，支持最高 120 FPS。网页显示解码和绘制速度，受画面复杂度、网络、客户端及同时观看数量影响。显示器的实际刷新率还取决于本机屏幕设置。

- `make web-stop && make web-start KVM_REFRESH=60` 恢复本板原厂 EDID，下次普通启动使用已保存的首选刷新率。
- `make web-stop && make web-start KVM_REFRESH=120` 切回高帧率。
- `make web-start KVM_REFRESH=keep` 跳过 EDID 设置。显式设置 KVM_HDMI、强制 UVC、关闭 HDMI 或 MPP、使用 BOARD=generic 时也不改 EDID。
- `make web-stop && make web-start KVM_FPS=60` 仅限制 MJPEG 编码上限，不修改默认的输入模式选择。
- 服务停用时可单独运行 `make build/opi5-edid && ./build/opi5-edid 60` 恢复原始 EDID。切换模式可能短暂黑屏。仅运行 web-stop 不会改变输入端 EDID。

board/opi5_edid.c 通过 V4L2 在运行时设置 HDMI 接收器，匹配本机原厂或本次测试过的 256 字节 EDID 才会写入。若当前内容已是目标配置则跳过。该设置未写入启动镜像，重启后请按原流程运行 make web-start。板级 EDID 逻辑已集成到启用此功能的 kvmweb 内，KVM_REFRESH=keep 可跳过。若系统休眠，输入可能暂时回退 UVC，唤醒信号源后自动重试。

### HDMI 帧率与带宽

KVM_ENCODER 默认 auto，在启用 MPP 的版本中先尝试 RGA + MPP，初始化或编码失败时回退软件 JPEG。可用 KVM_ENCODER=sw 指定软件，KVM_ENCODER=mpp 严格要求硬件，后者失败时 HDMI 不可用，自动选源仍可使用 UVC。动态链接的硬件版本要求系统存在对应运行库，不带这些库的平台应编译 MPP=0。

KVM_FPS 范围 1–120，MPP 默认跟随输入刷新率，软件默认目标 45。KVM_JPEG_QUALITY 默认 82（范围 30–95）。两项仅影响板载 HDMI。UVC 仍使用采集卡输出的 MJPEG。MJPEG 顶栏 FPS 按实际绘制到画布的帧统计，后台标签页暂停视频订阅。修改后停止并重新启动服务，刷新浏览器。

```sh
make web-stop
make web-start KVM_FPS=30 KVM_JPEG_QUALITY=76
```

上述参数适合降低带宽和 CPU 占用。恢复默认时执行 `make web-stop && make web-start`。仅执行 make web 不会重启正在运行的服务。单个前台网页的 JPEG 流量可按平均帧大小乘以帧率估算。测试桌面约 399 KB/帧，40 FPS 时约 128 Mbit/s，实际流量随画面和观看端数量变化。无前台订阅时 HDMI 继续采集和检测信号，释放空闲的编码器。

板载 BGR24 经 V4L2 导出 DMA-BUF，由 RGA 转换为 NV12，再交给 MPP 输出 JPEG。硬件路径避免 CPU 复制原始整帧，压缩数据仍需复制。若 DMA 导出或直接导入失败，程序会尝试中间缓冲区并记录 staging buffer。软件路径把 BGR/RGB 复制到可缓存内存再编码。可用 `journalctl -b _SYSTEMD_USER_UNIT=opi-kvm.service -n 30` 检查 encoder、dma 及回退日志。

### 实时推送与控制

* /video 由服务端主动推送二进制 JPEG。每次切源前先发文本 `source:rw:<16位句柄>:HDMI IN`，也可能为 ro 或 UVC。每个观看端最多积压 3 帧，客户端每收到一帧就回复 A，窗口满时暂停，恢复后只取最新帧。H 表示后台暂停，S 表示前台恢复。每 3 秒重复可见性消息兼做保活。
* /control 上行使用 8 字节键盘报告或 6 字节绝对鼠标报告。绘制首帧后和持续绘制时约每 300 毫秒发送 F 加该视频句柄。句柄只用来关联当前画面，连接须通过来源检查并携带加载首页时签发的会话 Cookie。R 释放，P 保活。断线、切源、失焦均释放控制。两条连接在任意一条断开后一起重连。
* 旧客户端可继续使用 /console 的 V 请求协议。新版网页无需逐帧请求。capture_copy 和带等待上限的 capture_wait 仍可供本地 C 业务使用。


### 编译选项

| 目标 | 命令 |
| --- | --- |
| 本机双输入，默认 HID 与 CivetWeb | `make web` |
| 明确编入板端硬件编码适配器 | `make web MPP=1` |
| 排除 MPP 与 RGA，仅用通用软件编码 | `make web MPP=0` |
| 测试编码器，内存生成 BGR 色条并解码检查 | `make test-jpeg` |
| 其他 Linux 板，仅 UVC，已配置 HID 节点 | `make web BOARD=generic HDMI=0` |
| 只用 HDMI IN，无 USB 键鼠 | `make web UVC=0 USB=0` |
| 只用 UVC 观看，无 USB gadget 和 libjpeg 依赖 | `make web BOARD=generic HDMI=0 USB=0` |
| 业务程序使用静态库，不构建 HTTP | `make modules HTTP=0` |
| 业务自备视频和 HID 适配器 | `make modules HTTP=0 HDMI=0 UVC=0 USB=0` |
| 内存测试覆盖选源、断流、恢复、只读、推流窗口、暂停和旧会话 | `make test-video` |

HDMI、UVC、USB、HTTP 默认均为 1。BOARD=opi5 且找到 Rockchip 与 RGA 开发头文件时自动选择 MPP=1。BOARD=generic 默认关闭 MPP。MPP=1 需提供 rockchip_mpp、rga 开发库、头文件及 /dev/mpp_service、/dev/rga、DMA heap 访问权限。交叉编译时显式指定 MPP 和 MPP_INCLUDE。Make 按选项排除源文件和库，平台适配层使用 WITH_HDMI、WITH_UVC、WITH_USB 宏。HTTP=0 时 web 只构建 build/libkvm.a，不能启动网页。BOARD=generic 跳过香橙派专用 USB 初始化和 ACL 操作。默认 make 仍用于命令行工具。切换选项后重新执行对应构建命令。变更编译器或架构时先 make clean。systemd 只用于 web-start 等管理命令，其他系统可在工程根目录直接运行 ./build/kvmweb。

服务运行时先用原选项执行 `make web-stop`，再按需启动其中一种模式。

```sh
make web-start
make web-start KVM_SOURCE=hdmi
make web-start KVM_SOURCE=uvc
make web-start BOARD=generic HDMI=0 USB=0 KVM_UVC=/dev/video2
```

KVM_SOURCE 默认 auto，强制模式只尝试指定源。KVM_HDMI 可覆盖按 sysfs 名称 hdmirx 发现的节点。KVM_UVC 覆盖默认 MS2109S by-id 路径，其他采集卡建议配置稳定设备链接。旧用法 `./build/kvmweb /dev/video1` 强制指定 UVC。KVM_KBD 和 KVM_MOUSE 指向键盘及绝对鼠标字符设备，使用自定义节点时需自行配置访问权限和报告描述符。

### C 模块边界

* include/capture.h 与 src/capture.c 实现进程内单个输入管理器，使用 POSIX 线程和单调时钟。移植已有输入时，实现 video_source 的 open/read/close，在独立平台文件中绑定对应驱动并通过 PORT_MK 引入。src/runtime.c 按 HDMI 优先、UVC 备用的顺序组装输入列表。read 返回 1 表示 JPEG 可借用至下次读取或关闭，0 表示跳帧或短超时，负数表示应重新打开。每个观看端持有独立的 video_cursor。切源会改变 generation。
* platform/common/v4l.c 处理 V4L2 MMAP 单平面与多平面接口（一个连续内存平面）。platform/common/v4l_input.c 读取视频时序，platform/rockchip/input.c 探测板载接收器与 extcon 状态。video/hdmi.c 管理帧的获取和归还，通过 video/pipeline.c 调用选定的编码器。移植时按 include/kvm_encoder.h 实现编码器，在独立的 port.mk 里设置 CODECS_SRC。共享像素转换的双路编码可通过 pair 回调提供。实测格式为 BGR24 1080p60。另有 RGB24 和连续 NV12/16/24 转换路径，NV 按 BT.709 有限范围处理，尚未实机验证。当前 V4L2 接收器只采集逐行、单内存平面的图像。HAL 可表示最多四个平面。不同厂商可替换整个输入适配器，无需使用 Rockchip SDK。
* src/console.c 处理控制权、超时、按键释放及过期输入。通过 console_init 注入 kvm_hid 或传 NULL 设为只读。每条控制连接持有一个 viewer，定期调用 console_tick，断开调用 console_disconnect。CivetWeb 依赖集中在 web 目录。
* 更换传输实现时，使用 stream_open 绑定源信息和帧发送回调。回调在推流线程执行，数据只在回调期间有效，成功返回非零。由连接所属线程串行调用 stream_ack 和 stream_visible，在客户端确认画面后通过 stream_displayed 关联控制会话。先调用 stream_close 等待推流线程退出，再释放回调上下文。内存示例见 tests/stream.c。
* USB=0 不编入 Linux HID 设备访问层。报告编码保留在核心库，方便业务注入自有发送回调。非 POSIX 平台还需替换线程、锁和计时。板级初始化与业务逻辑彼此独立。

业务程序直接取帧的示例见 examples/video.c。默认双输入执行 `make video-probe && ./build/video-probe`，会打印约 5 秒的帧信息，不操作键鼠。测试前先停止占用采集设备的服务。

## 鼠标坐标与兼容性

* 网页使用 /dev/hidg0 键盘和 /dev/hidg2 绝对鼠标，保留 /dev/hidg1 相对鼠标给原有命令行程序。旧版升级前先执行 `make web-stop`，然后编译并启动新版。USB 会短暂断开并重新枚举，之后刷新其他旧标签页。
* 浏览器依据画布实际显示区域把 X 和 Y 分别映射到 0–32767，排除网页黑边。支持适应窗口、全屏、原始尺寸和滚动偏移。接管后隐藏本地箭头，只显示回传的目标指针。画面回传有延迟，移动过程中可能有短暂差距。
* 当前针对 HDMI 显示完整桌面的情况。若笔记本是扩展屏且 HDMI 为副屏，或信号中自带黑边，建议在笔记本选择复制显示或仅使用 HDMI 屏。网页没有实现多屏桌面自动标定。
* 对接 C 库时，绝对鼠标调用 `kvm_absolute`，松开按键时保持最后的 X/Y。旧的 `kvm_mouse` 和 `kvm_release_all` 适用于相对鼠标。勿向绝对端点发送相对报告。

## 仅使用命令行

靠网口的 Type-C 保持独立供电，靠蓝色 USB 接口的 Type-C 数据口连接 PC。先接线再启动。通过 SSH 在板上执行以下命令。

```sh
cd ~/opi-hid-c
make -j4
make test
sudo ./build/hidctl start
sudo ./build/hidctl status
```

看到 `profile=hid udc=fc000000.usb state=configured nodes=ok backup=yes` 即表示当前为键鼠模式。只在 USB 连接的 PC 上观察效果。

| 命令 | 行为 |
| --- | --- |
| `sudo ./build/hidtest probe` | F24 按下、释放，鼠标先右移再左移。已有 F24 快捷键时跳过。 |
| `sudo ./build/hidtest move` | 延迟 3 秒，左右各移动 60 个相对单位。 |
| `sudo ./build/hidtest move 30 -10` | 立即向右上方移动，数值为相对位移。 |
| `sudo ./build/hidtest type 'Hello 5!'` | 等待 5 秒让你切到空白编辑器，再按美式键盘布局输入。关闭大写锁定，不发送回车。 |
| `sudo ./build/hidtest click left` | 在光标当前位置单击。可选 left、right、middle。 |
| `sudo ./build/hidtest wheel -1` | 垂直滚轮，负值和正值对应两个方向。 |
| `sudo ./build/hidtest release` | 释放键盘和鼠标按键。 |
| `sudo ./build/hidctl stop` | 先结束写入程序，再执行本命令恢复 ADB。 |

程序没有设置自启动。切换时会短暂断开 USB，不影响以太网 SSH。启动时需要原厂 `usbdevice.service` 和仅包含 ADB 的 Rockchip 配置。运行时属性快照保存在 `/run/opi5-hid/original.json`，只读取固定顺序的九个字段。不要手改快照或并行运行不同版本的切换工具。USB 标识 1d6b:0104 仅作实验，产品请使用已分配的标识。

若启动失败，先查 status。出现 absent 时检查接线。枚举超时会保留配置供诊断，可在接好线后执行 stop 再 start。USB 断线后业务进程应关闭旧句柄，待设备恢复后重新打开。重新解压时如板端时钟偏差很大，可用 `tar -xzmf` 按板端时钟设置文件时间。

## 模块和移植范围

| 文件 | 职责 |
| --- | --- |
| include/kvm_hid.h、src/kvm_hid.c | 独立 C 核心，包含报告描述符、8 字节键盘、4 字节相对鼠标和 6 字节绝对鼠标报告、US ASCII 转换。无需 Linux 系统调用。 |
| include/kvm_linux.h、src/kvm_linux.c | Linux 写入适配器，维护设备句柄、协作文件锁、非阻塞写入和超时。 |
| board/opi5.c | 独立的管理命令 hidctl，配置 ConfigFS、暂停或恢复 ADB。该模块依赖当前板卡的 UDC、配置路径及 systemd。 |
| examples/hidtest.c | 直接链接静态库的命令行示例，含组合键状态、移动、点击、滚轮和文本演示。 |
| tests/test.c、tests/cli.c | 内存回调单测和虚拟终端字节检查，均不向 PC 发送输入。 |

其他 Linux 板如果已提供同样的 HID 描述符，只需构建 `make build/libkvmhid.a` 并传入实际节点。命令行可用 KVM_KBD 和 KVM_MOUSE 指定节点。其他板子的 USB 初始化需要按平台适配，勿直接套用 opi5.c。

移植到 MCU 时仅编译 src/kvm_hid.c，提供标准整数类型和 errno 常量，使用本库导出的两个描述符配置对应接口。构造 `kvm_hid h = {my_usb_send, context};`，按 dev 选择端点。回调若异步发送必须在返回前复制数据。报告未包含 Report ID。

## 业务程序直接调用

```c
#include "kvm_linux.h"

int send_example(void)
{
    kvm_linux io;
    int rc = kvm_linux_open(&io, "/dev/hidg0", "/dev/hidg1", 800);
    if (rc) return rc;
    uint8_t f24 = 0x73;
    rc = kvm_keyboard(&io.hid, 0, &f24, 1);
    if (!rc) rc = kvm_keyboard(&io.hid, 0, NULL, 0);
    if (!rc) rc = kvm_mouse(&io.hid, 0, 12, 0, 0);
    int up = kvm_release_all(&io.hid);
    kvm_linux_close(&io);
    return rc ? rc : up;
}
```

在工程根目录使用 `cc -std=c11 -Iinclude app.c build/libkvmhid.a -o app` 链接包含 main 的应用。函数返回 0 表示成功，失败返回负 errno。键盘每次提交完整状态，支持 6 个普通键加 8 个修饰位。鼠标按键是完整位掩码，X、Y、滚轮分别为 −127 到 127。更大的位移由业务层拆成多条报告。键值采用 HID Usage，不直接使用网页 keyCode。

长连接应用应在初始化时打开一次，保持 io 对象地址不变。建议由一个工作线程按顺序写入，其他回调只校验和排队。输入会话断开、超时或页面失焦时释放所有按键。不要在每个 HTTP 请求结束时释放，否则会破坏拖动和组合键。

## 网页服务的构建与实现

已有板端工程从 Ubuntu Jammy 的 ARM64 软件包中提取了 CivetWeb 1.15 头文件和动态库到 build/deps/usr，未全局安装。源码包不包含这些二进制依赖。新设备需有 C11 编译器、Make、Linux V4L2 头文件、systemd、sudo、openssl 命令、md5sum、acl 和启用 WebSocket 的 libcivetweb-dev。可在软件源正常的 Ubuntu 上安装依赖后运行 `make web`。默认 `make` 仍只构建 HID 工具。

* platform/common/uvc.c 直接采集 MJPEG，默认请求 1920×1080、20 FPS。采集卡按 by-id 选择 index0，index1 是元数据节点。启用 HDMI 时还需 libjpeg-dev，建议 libjpeg-turbo。
* web/server.c 通过 [CivetWeb C 接口](https://github.com/civetweb/civetweb/blob/v1.15/include/civetweb.h) 提供根页面及统计 API。web/transport.c 注册 /video、/h264、/control 和旧版 /console WebSocket。web/access.c 管理网卡地址、同网段检查、可选的 Digest 登录和 WebSocket 会话。Host 必须为板上当前的 IPv4 地址，浏览器 Origin 必须与访问地址一致。使用单一控制会话、断线释放与超时保护。浏览器无法直接在香橙派执行 shell。视频帧更新只说明采集卡在输出，不保证 HDMI 有有效画面。
* web/index.html 包含显示、焦点控制和物理键映射。二进制上行是 8 字节键盘或 6 字节绝对鼠标报告，默认视频下行为 JPEG，H.264 下行每条二进制消息对应一个 Annex B 访问单元。鼠标报告依次是按键掩码、X 与 Y 各两个小端字节、有符号相对滚轮。旧版 V 请求画面，R 释放，P 保活，Esc 和 Shift 均通过标准键盘报告传送。

## 测试记录

更新后的按需编码版本在 1080p120 HDMI IN 下，将 H.264 上限临时设为 120，单路 5 秒收到 566 帧，约 113 FPS、15.2 Mbps，解码成功且 JPEG 输出为零。与 MJPEG 同时观看时，H.264 5 秒收到 516 帧，约 103 FPS。一秒统计窗口内两种编码各 101 帧，RGA 只转换了 101 次。无观众时输入为 120 FPS，JPEG、H.264、RGA 均为零。以上是特定画面下的网络接收与设备端统计，浏览器绘制帧率取决于客户端。

本机实测 HDMI IN 锁定 1920×1080p120，像素时钟约 297 MHz。硬件 MJPEG 编码器观察到约 118–120 FPS。单个本机 WebSocket 接收测试 8 秒取得 943 帧，单帧约 333 KB。两个网页同时观察到每页约 87–94 FPS。以上分别是输入、编码、接收和绘制指标，不能互相替代。

本机 1080p60 BGR24 经 DMA-BUF、RGA、MPP 回传，两个本机网页均观察到 60 FPS。独立 WebSocket 客户端在简单浏览器画面下 8 秒收到 481 帧，单帧约 99 KB。测试时先故意停在三帧未确认状态，确认未关联画面时输入返回 stale，关联后独立控制通道可以发送 Shift。此结果仅代表当时的画面和网络。

新版实测采用 Windows 笔记本、1920×1080 回传。已核对网页右下与左上两处落点，适应窗口和原始尺寸均能命中设置搜索框或清除按钮。直接输入 2109、退格至 210、清空。旧版另已验证 OpenWrt 的 BusyBox 终端。

板端 GCC 11.4、AArch64。已验证 C 程序接管现有配置、恢复 ADB、再次启动 HID、重复 start。Windows 记录到 F24 按下和释放相隔约 63 毫秒，光标横坐标 3753 → 3763 → 3750。点击、滚轮及文本使用虚拟终端验证报告字节，未对用户桌面执行。
