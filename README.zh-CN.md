# ChatService 中文说明

**语言 / Language:** [English](README.md) | [中文](README.zh-CN.md)

ChatService 是一个基于 muduo 的 TCP 聊天系统，支持登录、在线用户列表、私聊、聊天室、房间消息和压力测试。服务端使用行分隔 JSON 协议，每一条 TCP 消息都是一个 JSON 对象加一个换行符 `\n`。

当前版本增加了 SQLite 持久化：私聊消息和房间消息会写入服务端数据库，客户端重新登录后可以按会话加载历史消息。

## 本地/测试环境架构升级（尚未线上部署）

本次改造已经在本地完成并验证，但**没有部署到生产域名**。

- 密码使用 OpenSSL PBKDF2-HMAC-SHA256、随机 16 字节盐和 210,000 次迭代；
- 会话令牌为随机 256 位值，数据库只保存 SHA-256 摘要；
- SQLite 迁移新增 `users`、`sessions`、`friendships`、
  `friend_requests`、`rooms`、`room_members`、`files`，原有
  `messages` 数据保留；
- 私聊、私聊历史、文件消息和视频通话仅允许已接受的好友；
- 在线/离线状态只广播给好友；
- 文件通过 HTTP `POST /api/upload` 上传，TCP/WebSocket 只传元数据，
  默认上限 25 MiB，并使用 MIME 白名单和 UUID 存储名；
- 原有 WebRTC 媒体链路和视频信令消息保持不变；
- Qt 已支持注册和密码登录；好友管理、图片/文件发送本轮以 Web 为主。

完整协议见 [docs/PROTOCOL.md](docs/PROTOCOL.md)。

迁移前必须备份数据库：

```powershell
.\tools\backup_database.ps1 -Database .\chat_history.sqlite3
```

脚本使用 SQLite 在线备份 API，并对备份执行 `PRAGMA integrity_check`、
输出 SHA-256 摘要，并写入包含 UTC 时间、完整性结果和文件哈希的 `manifest.json`，
同时生成独立的 `manifest.sha256`。SQLite `.backup` 生成的数据库才是规范恢复输入；
原始数据库与 WAL/SHM 副本只用于诊断，不保证构成同一时间点的恢复集。独立清单摘要
可发现意外不一致，但不是数字签名。`-OutputRoot` 同时支持相对路径和绝对路径。
备份写入 Git 已忽略的目录，迁移期间必须保留，用于回滚。

### 本地验证命令

```sh
sudo apt install cmake build-essential libboost-dev libsqlite3-dev libssl-dev
cmake -S . -B build -DCHATSERVICE_BUILD_TESTS=ON
cmake --build build -j
ctest --test-dir build --output-on-failure

cd ws-gateway
npm install
npm run check
npm test
```

隔离的服务端与网关启动后，必须单独运行真实 HTTP 上传链路，不能只依赖带可选分支的
TCP 测试：

```sh
CHAT_TEST_UPLOAD_BASE=http://127.0.0.1:9000 \
  node tests/e2e_http_upload_test.js
```

启动服务端和网关时，必须给两者配置同一个未提交到 Git 的内部上传密钥，长度至少
32 个字符。例如在同一个本地测试 shell 中：

```sh
export CHATSERVICE_INTERNAL_SECRET="$(openssl rand -hex 32)"
./build/bin/chat_server --db /tmp/chatservice-local.sqlite3 &
cd ws-gateway
npm start
```

缺少该值时文字聊天仍可用，但 `POST /api/upload` 会以 HTTP 503 安全失败。普通用户
上传仍必须提供 Bearer 会话令牌；内部密钥只保护本机网关到 C++ 服务的元数据注册边界。

### 手工测试清单

1. 备份数据库并确认完整性为 `ok`；
2. 注册两个用户，验证重复用户名和错误密码被拒绝；
3. 完成好友申请、接受和持久好友列表；
4. 验证断线/重连时好友收到离线/在线状态；
5. 验证好友文本消息和历史记录；
6. 验证图片预览、普通文件下载、大小限制和 MIME 拒绝；
7. 验证视频邀请、接受、拒绝、挂断和 WebRTC 信令；
8. 编译 Qt，验证注册、密码登录、文本、房间和历史；
9. 在测试环境通过 Nginx 验证 `/` 与 `/ws`，上传则通过回环端口 9000 运行强制 HTTP
   E2E；
10. 验证普通客户端即使有有效用户令牌，也不能直接伪造 `register_file`；
11. 全部通过后再安排生产数据库备份和部署。

网关内部的 `GET /uploads/...` 仍不校验身份。本阶段的 Nginx 模板刻意不暴露上传与
下载路由；必须保持 9000 端口仅回环可达。计划中的下载鉴权完成前，不应在公网环境
部署敏感文件。

## 目录结构

```text
ChatService/
|-- CMakeLists.txt          # 服务端、命令行客户端、压力测试工具的 CMake 入口
|-- README.md
|-- README.zh-CN.md
|-- common/                 # 通用配置、JSON 和命令协议
|-- server/                 # muduo 聊天服务端
|-- client/                 # 命令行客户端
|-- tools/                  # stress_client 压力测试工具
|-- tests/                  # CTest 测试
|-- qt-client/              # Qt 6 Widgets 图形客户端
`-- muduo/                  # 项目内置 muduo 源码
```

## 服务端从 0 构建

服务端依赖 muduo，当前顶层工程面向 Linux / WSL 构建，不建议直接在 Windows 原生命令行里构建服务端。

以 Ubuntu / WSL 为例，先从 GitHub 克隆项目并安装依赖：

```sh
git clone <your-repo-url> ChatService
cd ChatService
sudo apt update
sudo apt install cmake build-essential libboost-dev sqlite3 libsqlite3-dev libssl-dev
```

然后在仓库根目录配置并编译：

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure
```

构建完成后，可执行文件在：

```text
build/bin/chat_server
build/bin/chat_client
build/bin/stress_client
```

启动服务端：

```sh
./build/bin/chat_server
```

如果要指定 SQLite 数据库文件位置，可以使用环境变量或命令行参数：

```sh
CHATSERVICE_DB_PATH=/var/lib/chatservice/chat_history.sqlite3 ./build/bin/chat_server
./build/bin/chat_server --db /var/lib/chatservice/chat_history.sqlite3
```

## 服务端监听地址和客户端连接地址

这两个概念必须分开：

- 当前仓库服务端监听地址在 `common/Config.h` 里配置为 `127.0.0.1:8888`。
- Qt 客户端默认连接本地 TLS 测试入口 `localhost:9443`。

`chat_server` 的 8888 明文监听器只能保留在回环地址。Qt 使用 `QSslSocket` 严格校验
证书链和主机名，再由 `tools/tls-proxy.js` 把 TLS 流量转发到回环监听器；没有明文回退。
命令行客户端仍是固定回环地址的本地测试工具，不是公网客户端。当前云目标未知，未执行部署。

## Qt 图形客户端从 0 构建

Qt 客户端是独立的 Qt 6 Widgets 工程，目录是 `qt-client/`。它可以在 Windows 或 Linux 上构建。

### Windows 构建

先安装 Qt 6，并确保安装了与你的编译器匹配的套件，例如 MSVC 64-bit 或 MinGW 64-bit。

如果使用 MSVC 套件，示例命令如下：

```bat
git clone <your-repo-url> ChatService
cd ChatService
cmake -S qt-client -B build-qt-client -DCMAKE_PREFIX_PATH=C:\Qt\6.7.0\msvc2019_64
cmake --build build-qt-client --config Release
```

如果使用 MinGW 套件，示例命令如下，路径请按本机 Qt 安装目录调整：

```bat
git clone <your-repo-url> ChatService
cd ChatService
cmake -S qt-client -B build-qt-client -G "MinGW Makefiles" -DCMAKE_PREFIX_PATH=C:\Qt\6.7.0\mingw_64
cmake --build build-qt-client
```

多配置生成器的 exe 通常在：

```text
build-qt-client\Release\chat_gui_client.exe
```

MinGW Makefiles 等单配置生成器的 exe 通常在：

```text
build-qt-client\chat_gui_client.exe
```

### Linux 构建

安装 Qt 6 开发包：

```sh
sudo apt update
sudo apt install cmake build-essential qt6-base-dev
```

构建 Qt 客户端：

```sh
git clone <your-repo-url> ChatService
cd ChatService
cmake -S qt-client -B build-qt-client -DCMAKE_BUILD_TYPE=Release
cmake --build build-qt-client
```

运行：

```sh
./build-qt-client/chat_gui_client
```

## Qt 客户端使用方式

普通用户打开客户端后需要输入用户名和密码登录。Host 和 Port 默认隐藏，默认连接
`localhost:9443`。本地自签测试 CA 可通过 `CHATSERVICE_CA_CERT` 指定；系统已信任的
正式证书不需要该变量。

如果需要连接本地测试服务端或其他服务器，点击登录页的 `Advanced Settings`，手动修改 Host 和 Port。

登录后左侧包含：

- 当前用户信息；
- 在线用户列表；
- 已加入房间列表；
- 最近会话列表。

右侧是当前选中的会话：

- 每个私聊都有独立消息视图；
- 每个房间都有独立消息视图；
- 后台会话收到消息时会显示未读数量；
- 第一次打开私聊或房间时会自动向服务端请求历史消息；
- 当前打开的会话收到新消息时会自动滚动到底部。

## Web 端一对一视频通话

Web 客户端现在支持一对一 WebRTC 视频通话。音视频数据直接在两个浏览器之间传输，不经过 C++ 聊天服务端或 Node.js WebSocket 网关。服务端只转发：

```text
call_invite / call_accept / call_reject / call_busy
call_cancel / call_hangup / call_timeout / call_error
webrtc_offer / webrtc_answer / ice_candidate
```

`server/CallManager.*` 为每个非空闲用户维护 `calling`、`ringing` 或 `in_call` 状态。一次呼叫会同时占用呼叫方和被呼叫方，因此同一个用户不能同时参加两路通话，但 Alice/Bob 与 Charlie/David 可以并行建立两路互不相关的通话。WebRTC 信令只有在双方属于同一个已接受的 `call_id` 时才会被转发。

本地测试：

```sh
# 终端 1
./build/bin/chat_server

# 终端 2
cd ws-gateway
npm ci
npm start

# 终端 3（仓库根目录）
python3 -m http.server 8080 --directory web-client
```

打开两个 `http://localhost:8080` 标签页，在 Advanced Settings 中把 Gateway 设为 `ws://localhost:9000`，分别登录 `alice` 和 `bob`。Alice 点击 Bob 旁边的 `Video Call`，Bob 接听并允许摄像头、麦克风权限。

还应测试拒接、30 秒无人接听超时、拒绝媒体权限、忙线，以及 Alice/Bob 和 Charlie/David 两路通话同时进行。

生产环境注意事项：

- `localhost` 通常可以直接使用摄像头和麦克风；公网页面必须使用 HTTPS。
- HTTPS 页面必须使用 WSS 信令，现有前端会自动选择 `wss://当前域名/ws`。
- 当前仅配置开发用 STUN：`stun:stun.l.google.com:19302`。
- 受限 NAT 或对称 NAT 环境需要在 `web-client/webrtc.js` 的 `RTC_CONFIG` 中增加 TURN 服务和凭据。
- 本版本不包含群组会议、SFU 或 MCU，严格保持一对一通话。

## SQLite 持久化

服务端通过 `server/ChatStorage.*` 管理 SQLite，不把 SQL 分散到业务代码里。

默认数据库文件是：

```text
chat_history.sqlite3
```

它位于服务端进程当前工作目录下。例如你在仓库根目录执行 `./build/bin/chat_server`，数据库就会出现在仓库根目录。

启动时会启用：

```sql
PRAGMA journal_mode=WAL;
PRAGMA synchronous=NORMAL;
```

私聊会话 id 会归一化，例如 `alice` 和 `bob` 的私聊统一保存为：

```text
private:alice:bob
```

所以 `alice -> bob` 和 `bob -> alice` 会加载同一个历史线程。

如果需要导出历史消息，可以在服务端停止后或对稳定数据库副本执行：

```sh
./build/bin/chat_server --db chat_history.sqlite3 --dump-history history_dump.json
```

## JSON 协议简表

登录：

```json
{"type":"login","username":"alice","password":"correct horse battery staple"}
```

在线用户：

```json
{"type":"users"}
```

私聊：

```json
{"type":"private","target":"bob","message":"hello"}
```

创建、加入、离开房间和发送房间消息：

```json
{"type":"create_room","room":"lobby"}
{"type":"join","room":"lobby"}
{"type":"leave","room":"lobby"}
{"type":"room_msg","room":"lobby","message":"hello everyone"}
```

加载历史消息：

```json
{"type":"history_private","peer":"bob","limit":50}
{"type":"history_room","room":"lobby","limit":50}
```

在当前有权访问的会话中搜索文字消息：

```json
{"type":"search_history","conversation_type":"private","conversation_id":"bob","query":"发布阻塞","limit":20}
{"type":"search_history","conversation_type":"room","conversation_id":"lobby","query":"部署","before_message_id":"42"}
```

历史响应示例：

```json
{"type":"history_private_result","peer":"bob","messages":[{"id":1,"sender":"bob","receiver":"alice","content":"hello","created_at":1710000000}]}
{"type":"history_room_result","room":"lobby","messages":[{"id":2,"sender":"alice","room":"lobby","content":"hello everyone","created_at":1710000000}]}
```

## 命令行客户端

构建服务端工程后，可以运行命令行客户端：

```sh
./build/bin/chat_client
```

支持命令：

```text
REGISTER alice password123 Alice
LOGIN alice password123
LOGOUT
USERS
PRIVATE bob hello
CREATE_ROOM lobby
JOIN lobby
LEAVE lobby
ROOM_MSG lobby hello everyone
HISTORY_PRIVATE bob 50
HISTORY_ROOM lobby 50
SEARCH_PRIVATE bob 查询内容
SEARCH_ROOM lobby 查询内容
```

退出命令行客户端：

```text
/quit
```

## 压力测试

C++ 压测工具会在专用测试数据库中为 `stress_N` 注册测试账号、完成密码登录、加入
各自的测试房间，再发送房间消息。`stress-test/` 下的 Python 压测工具还会在私聊模式
中先建立成对好友关系；账号/好友准备发生在正式消息计时之前。不要把压测指向生产库。

构建后运行：

```sh
./build/bin/stress_client --clients 1000 --duration 60 --csv stress_results.csv
```

本地快速测试可以减少并发数量：

```sh
./build/bin/stress_client --clients 20 --duration 5 --csv stress_results_smoke.csv
```

常用参数：

```text
--clients N
--duration SECONDS
--host HOST
--port PORT
--csv PATH
```
