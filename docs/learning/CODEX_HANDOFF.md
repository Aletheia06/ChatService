# ChatService Codex 交接材料

> 生成日期：2026-07-16
> 记录时 HEAD：`4aae2083e440ad4db0386fb6da0cf9c856304ab9`
> 用途：供新的 Codex 对话从阶段 2 继续工作。本文只做交接，不代表阶段 2 已启动。

## 1. 项目基本信息

### 项目目标

ChatService 是一个以 C++/Muduo TCP 服务为核心的模块化聊天项目。当前目标是在保留
Qt 客户端、浏览器客户端、WebSocket 网关和 WebRTC 一对一通话的前提下，逐阶段补齐
认证、好友、文件、消息可靠性、房间持久化、工程测试和部署准备。同时，仓库需要留下
足以帮助用户阅读、调试和从零重建关键链路的学习证据。

本项目遵守以下硬边界：先在本地或测试环境验证；数据库迁移前必须备份；不得自动推送；
当前云服务器目标未知，任何历史服务器信息均已失效，未经用户重新提供并确认不得执行
云端连接、探测或部署。

### 仓库与分支

- 根目录：`D:\desk\programming\MyProjects\ChatService`
- 当前分支：`learning-rebuild`
- 阶段 1 提交：`eecb23b89a78308ae34d4986c0bf4d2d7fc58248`
- 当前 HEAD：`4aae2083e440ad4db0386fb6da0cf9c856304ab9`
  （仅在阶段 1 之后增加云目标失效与部署门禁文档，没有阶段 2 代码）

### 构建方式

服务端工程只支持 Linux/WSL，顶层 CMake 使用 C++17：

```powershell
wsl.exe --cd /mnt/d/desk/programming/MyProjects/ChatService -- `
  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
wsl.exe --cd /mnt/d/desk/programming/MyProjects/ChatService -- `
  cmake --build build
wsl.exe --cd /mnt/d/desk/programming/MyProjects/ChatService -- `
  ctest --test-dir build --output-on-failure
```

阶段 1 时当前 WSL 缺少标准开发包，未成功完成干净的顶层 CMake/CTest，因此使用
G++ 13.3 对 20 个翻译单元进行 C++17 手工全量编译并链接四个测试。不要把该结果描述
成标准 CI 已通过；具体命令见 `docs/learning/phases/PHASE_01_REPORT.md` 的 G 节。

Qt 客户端是独立 CMake 工程，当前使用 C++20 和 Qt 6：

```powershell
cmake --build build-qt-client --config Release
```

Node 网关要求 Node.js 18 或以上：

```powershell
Set-Location ws-gateway
npm ci
npm run check
npm test
```

### 主要目录及职责

| 路径 | 职责 |
|---|---|
| `common/` | JSON-Line 编解码、CLI 协议解析、服务端基础配置 |
| `server/` | Muduo 网络入口、连接会话、业务协调、SQLite、在线状态、房间和通话状态 |
| `server/security/` | PBKDF2 密码哈希、随机令牌和令牌摘要 |
| `server/services/` | 已存在的认证与好友服务边界 |
| `client/` | 原生 TCP 命令行客户端 |
| `qt-client/` | Qt 桌面客户端，目前直接使用明文 `QTcpSocket` |
| `web-client/` | 浏览器登录、好友、聊天、文件和 WebRTC UI |
| `ws-gateway/` | WebSocket/TCP 桥接及 HTTP multipart 上传 |
| `storage/migrations/` | 可阅读的 SQLite 迁移说明；实际迁移由 `ChatStorage::migrate` 执行 |
| `tests/` | C++ 单元/存储测试以及 TCP、HTTP 端到端测试 |
| `tools/`、`stress-test/` | 手工数据库备份和两套直接 TCP 压测工具 |
| `deploy/` | 历史部署模板和当前云目标安全门禁；目标未知时禁止执行 |
| `docs/learning/` | 架构、决策、调试、阶段报告和学习材料 |

### 技术栈和第三方依赖

- C++17 服务端、Muduo Reactor/TCP、项目内 JSON-Line 协议实现。
- SQLite3（WAL、外键、事务化迁移、单连接加互斥锁）。
- OpenSSL Crypto（PBKDF2、随机数、SHA-256）；阶段 2 尚未使用其 TLS 传输能力。
- Boost 与仓库内 Muduo 源码。
- Qt 6 Core/Widgets/Network，Qt 客户端当前按 C++20 构建。
- Node.js、`ws`、`busboy`；浏览器原生 WebSocket、Fetch 和 WebRTC API。
- PowerShell 备份脚本、Python 压测脚本；主要开发环境为 Windows 11 + WSL2 Ubuntu。

## 2. 九阶段计划

以下名称和范围沿用已确定计划，不重新拆分或扩大：

| 阶段 | 名称 | 核心目标 | 状态 |
|---|---|---|---|
| 1 | 认证聊天基线 | 整理并验证账号、密码、会话、好友、持久化消息、上传及客户端适配，建立可运行基线 | **已完成** |
| 2 | 传输安全 | 为公网原生 TCP 建立 TLS 安全入口和客户端证书校验；为 WebSocket 增加精确 Origin 白名单 | **未开始** |
| 3 | 会话与多设备管理 | 增加活跃会话查看/撤销、修改密码并撤销其他会话，以及网关心跳和空闲连接清理 | **未开始** |
| 4 | 好友关系与访问控制 | 增加持久化拉黑，并统一限制私聊、文件、好友申请、通话和在线状态访问 | **未开始** |
| 5 | 文件上传与资源管理 | 在现有上传基线上增加会话授权和短期签名下载，形成安全文件访问闭环 | **未开始** |
| 6 | 消息生命周期与历史记录 | 增加幂等重试、送达/已读、回复引用和两分钟内撤回 | **未开始** |
| 7 | 群聊能力 | 让房间和成员关系以 SQLite 为权威来源，重启可恢复；所有成员权限平等 | **未开始** |
| 8 | 可观测性、配置与持续集成 | 整理配置边界并建立 C++、Qt、协议、数据库和网关的 CI 构建测试，不自动部署或压测 | **未开始** |
| 9 | 搜索、部署准备与项目总验收 | 增加会话内简单历史搜索，完成部署准备和九阶段全量验收；云目标未知时只做本地/测试证据 | **未开始** |

当前没有“进行中”阶段。阶段 2 已暂停，尚未创建或修改实现代码。

## 3. 阶段 1 实际完成情况

阶段报告是最完整证据：`docs/learning/phases/PHASE_01_REPORT.md`。阶段 1 对应提交为：

`eecb23b89a78308ae34d4986c0bf4d2d7fc58248`

### 已实现功能

- 用户注册和密码登录；无密码登录旁路已移除。
- PBKDF2-HMAC-SHA256、随机盐、210,000 次迭代；密码不以明文保存。
- 256 位随机会话令牌、数据库仅保存 SHA-256 摘要、令牌恢复和显式注销。
- 同一用户多连接，第一条连接上线、最后一条连接离线；异常断线不自动撤销令牌。
- 用户搜索、好友申请、接受/拒绝、删除、持久化好友列表及好友范围 Presence。
- 私聊、文件消息和私聊历史的服务端好友权限检查；消息先落库再实时扇出。
- 浏览器 HTTP multipart 上传、MIME/大小/路径校验、随机文件名、SHA-256、临时文件
  原子发布和失败清理；网关以独立内部密钥注册元数据。
- Web 与 Qt 完成注册/密码登录协议适配，原有 WebRTC 信令保持可用。
- SQLite 迁移版本检查、手工备份脚本、协议文档和学习材料。

### 关键代码入口

| 链路 | 入口 |
|---|---|
| 进程启动 | `server/main.cc::main` |
| TCP 收帧 | `server/ChatServer.cc::ChatServer::onMessage` |
| 协议分发 | `server/ChatSession.cc::ChatSession::handleRequest` |
| 注册/登录/恢复/注销 | `ChatServer::registerUser/login/authenticate/logout` |
| 认证领域 | `server/services/AuthService.*`、`server/security/PasswordHasher.*` |
| 好友操作 | `ChatServer::sendFriendRequest`、`FriendService.*` |
| 私聊 | `ChatServer::sendPrivate`、`ChatStorage::savePrivateMessage` |
| 上传 | `ws-gateway/upload.js::handleUpload/receiveUpload` |
| 文件元数据与消息 | `ChatServer::registerFile/sendFileMessage` |
| 数据库迁移 | `server/ChatStorage.cc::ChatStorage::migrate` |

### 核心调用链

```text
客户端 JSON + 换行
→ muduo TcpConnection / Buffer
→ ChatServer::onMessage（处理粘包、半包和长度限制）
→ ChatSession::handleRequest（按 type 分发）
→ ChatServer 业务入口
→ AuthService / FriendService / UserManager / CallManager / ChatStorage
→ SQLite 或在线连接集合
→ makeJsonLine
→ TcpConnection::send
```

上传链路为：

```text
浏览器 POST /api/upload + Bearer token
→ ws-gateway/upload.js
→ validate_session
→ 流式写入 .uploading、校验并原子重命名
→ 携带内部密钥发送 register_file
→ ChatStorage::saveFile
→ 浏览器发送 image_message/file_message
→ 好友及上传者检查
→ messages 持久化并实时扇出
```

### 数据库结构

迁移版本为 1，运行时代码和 `storage/migrations/001_identity_friends_files.sql` 保持对应：

- `schema_migrations(version, applied_at)`；同时设置 `PRAGMA user_version=1`，未来版本拒绝启动。
- `users`：规范用户名、展示名、密码哈希、头像、状态、时间和可选简介。
- `sessions`：令牌摘要、用户、创建/过期/撤销/最近活动时间。
- `friendships`：规范化的无向好友对；`friend_requests` 保存申请状态和响应时间。
- `files`：文件 ID、上传者、原始/存储文件名、MIME、大小、URL、校验和、时间。
- `messages`：保留既有历史；旧表缺列时幂等增加 `message_type` 和 `file_id`。
- `rooms`、`room_members` 已建表，但当前运行时仍以进程内 `RoomManager` 为权威，
  重启会丢失成员状态；不能把阶段 7 宣称为已完成。
- 已建立会话、好友申请、文件和消息会话时间等索引。

任何后续迁移都必须先备份；不得通过降低 schema 版本绕过未来版本保护。

### 新增或升级的协议

- 认证：`register`、`login`、`authenticate`、`validate_session`、`logout` 及对应结果。
- 好友与 Presence：`search_user`、`send_friend_request`、`friend_request_received`、
  `friend_requests`、`accept_friend_request`、`reject_friend_request`、`remove_friend`、
  `friends`、`friend_online`、`friend_offline`。
- 文件：内部 `register_file`/`file_metadata`、`file_message`、`image_message`。
- 私聊/文件确认新增 `persistence_status` 和 `fanout_status`；后者只表示尝试发送，
  不是设备送达或用户已读。
- 原有房间、历史和 WebRTC 信令名称保持不变；用户名-only 登录不再兼容。

详细字段以 `docs/PROTOCOL.md` 和 `server/ChatSession.cc` 为准。

### 测试命令与结果

阶段报告记录的实际环境为 Windows 11、Node 24.15、npm 11.12、CMake 4.3、
WSL2 G++ 13.3 和已有 Qt MinGW Release 构建目录。

| 验证 | 实际命令或入口 | 结果 |
|---|---|---|
| Qt | `cmake --build build-qt-client --config Release` | 100% 通过 |
| 网关 | `npm run check`、`npm test`、`npm audit --omit=dev` | 3/3，0 已知漏洞 |
| C++ | 报告 G 节中的 `g++ -std=c++17 -Wall -Wextra` 手工编译/链接 | 20 个翻译单元及目标通过 |
| C++ 测试 | `chat_config_test_phase1`、`chat_protocol_test_phase1`、`chat_call_manager_test_phase1`、`chat_auth_storage_test_phase1` | 4/4 退出 0 |
| TCP E2E | `node tests/e2e_protocol_test.js`，配合临时本地服务和测试密钥 | 注册、认证、好友、多设备、消息、通话及失败路径通过 |
| HTTP E2E | `node tests/e2e_http_upload_test.js`，设置本地 `CHAT_TEST_UPLOAD_BASE` | 真实 multipart、元数据、下载字节比对和文件消息通过 |
| 压测烟雾 | C++ 2 用户/1 秒；Python private 4 条、room 8 条 | 均无丢失；仅证明直接 TCP 兼容 |
| 备份 | `tools/backup_database.ps1` 对测试库执行 | 源库和 `.backup` integrity_check 均为 `ok`，manifest 哈希匹配 |
| 浏览器烟雾 | 本地 8080/9000/8888 栈 | 注册、自动登录和进入主界面通过 |

测试完成后已确认本地 8080、8888、9000 端口关闭。阶段 1 没有连接生产数据库或部署线上。

### 已知问题和技术债务

- 尚未在干净 Linux 环境执行标准顶层 CMake/CTest；阶段 8 的 CI 必须补齐。
- Web Logout 按钮缺少稳定浏览器自动化；协议级注销已覆盖。
- 元数据已提交但网关响应丢失时，文件系统与 SQLite 可能出现模糊结果。
- 网关下载接口尚无鉴权；目标未知且部署模板禁止暴露该接口。
- 发送者其他设备没有实时消息回显，只能读取历史；送达/已读属于阶段 6。
- `rooms`/`room_members` 尚未接管运行时房间状态，属于阶段 7。
- SQLite 单连接加互斥锁简单但限制并发；没有实测瓶颈前不要提前引入连接池。
- 长期压力、网络抖动、磁盘写满和 SQLite I/O 故障尚未验证。

## 4. 当前准确状态

### Git 与阶段状态

- 阶段 1：已完成并提交。
- 阶段 2：尚未开始。对比阶段 1 提交到当前 HEAD，只有部署安全门禁文档/模板注释，
  `server/`、`common/`、`client/`、`qt-client/`、`web-client/`、`ws-gateway/`、
  `tests/`、`tools/`、`storage/` 和顶层 `CMakeLists.txt` 均无阶段 2 差异。
- 当前 tracked 工作区干净，没有尚未提交的代码或已跟踪文档修改。
- 整体工作区不是完全 clean，因为存在两个有意保留的未跟踪文档：
  - `docs/learning/MUDUO_FULL_STUDY_ROADMAP.md`：用户原有内容，禁止修改、删除、覆盖或误提交。
  - `docs/learning/CODEX_HANDOFF.md`：本交接文档，按用户要求暂不提交，由新对话检查后决定。

### 进程、端口和临时环境

- 交接检查时，Windows 和 WSL 均未发现仓库相关的 `chat_server`、`chat_client`、
  `stress_client`、`ws-gateway` 或 Web 静态服务进程。
- 8080、8888、9000 均无监听者；没有正在运行的阶段测试栈。
- 本地仍存在 `build-*`、`backups/`、日志、CSV 和 SQLite/WAL/SHM 测试产物；它们由
  `.gitignore` 排除，是历史构建/测试环境，不得为“清理工作区”而擅自删除。

### 云服务器状态

- 当前服务器目标是 **UNKNOWN / BLOCKED**。
- 所有历史 IP、域名、账号、端口、路径、服务名、配置、密钥和部署记录都不可使用。
- `README*`、Git 历史和 `deploy/` 中仍可能出现历史示例；它们不是当前服务器事实。
- 任何云操作前必须先阅读 `deploy/TARGET_STATUS.md`，由用户重新提供目标，展示脱敏摘要并
  再次确认。没有确认时禁止 SSH、探测、同步、备份、迁移、重启或部署。

## 5. 后续执行规则

从阶段 2 起采用用户最新指定的快速推进模式：

1. 只做当前阶段，禁止提前实现后续阶段。
2. 每阶段完成最小可用闭环，不追求一次解决所有技术债。
3. 默认只调用一次独立审查，单次仍以 5 分钟为硬上限。
4. 最新规则允许：只有审查发现阻塞问题时才进行一次第二次复查。该规则覆盖当前已提交
   `PHASE_EXECUTION_POLICY.md` 中“绝不复审”的旧表述；一般或重要但不阻塞的问题不复审。
5. 每阶段只运行新增测试、受影响模块回归和一个核心冒烟测试；全量构建/全量回归留到
   阶段 9 总验收。
6. 不重复扩写总体架构、知识地图和设计文档。每阶段只保留简短报告、一个阅读入口和
   一个从零重建练习；只有事实变化时才小幅修正文档。
7. 每阶段完成后立即创建原子 Git 提交并继续下一阶段，不等待用户逐阶段确认。
8. 不推送远程，不改写、压缩或删除已有提交。
9. 不执行线上部署；只有原计划到达对应阶段且用户重新提供、确认新服务器目标后，才可
   先做只读预检。数据库操作仍必须备份优先。
10. 不使用历史服务器信息，也不得从对话、仓库、Git 历史或 Agent 记忆中猜测新目标。
11. 永远显式排除用户的 `MUDUO_FULL_STUDY_ROADMAP.md`。

## 6. 阶段 2 启动信息

### 原始目标

阶段 2 名称为“传输安全”。目标是在不改变 JSON-Line 业务协议的前提下，消除公网原生
TCP 的明文传输风险，并让 WebSocket 只接受配置中精确允许的浏览器来源。

### 属于阶段 2 的内容

- 在本地/测试环境建立 TLS 入口代理，TLS 终止后只向回环地址的 Muduo 服务转发。
- Qt 公网连接改用 `QSslSocket`，严格验证证书链和主机名，不允许静默忽略 TLS 错误。
- CLI 若保留公网连接能力，也必须使用 TLS；明文客户端只允许明确的本地测试路径。
- WebSocket `upgrade` 阶段执行精确 Origin 白名单匹配；可信来源来自环境配置，禁止
  通配符和模糊字符串匹配。
- 测试来源必须通过测试环境变量显式声明，不能写入生产默认值。
- 拒绝事件只能记录必要元数据，不得记录令牌、密码或其他秘密。
- JSON 消息名称和字段保持不变；TLS 是传输层变化，不借机重写业务协议。

### 明确不属于阶段 2 的内容

- 登录限流、Argon2id、密码找回、会话管理页面、修改密码、心跳清理和用户拉黑。
- 下载鉴权、文件扫描、上传配额或孤儿文件后台清理。
- 消息幂等、送达/已读、回复、撤回、历史搜索和房间持久化。
- CI、监控告警、长期压力测试、生产证书申请或真实云服务器部署。
- 任何数据库 schema 变更；阶段 2 预计不需要数据库迁移。

### 预计修改文件

实施前应再次阅读并最小化实际范围，预计会涉及：

- `ws-gateway/config.js`、`ws-gateway/server.js`：Origin 配置和升级握手拒绝。
- `ws-gateway/config.test.js` 及一个小型 Origin 测试：允许、拒绝和配置失败路径。
- `qt-client/src/ChatClient.h/.cpp`、`ClientConfig.h`：`QSslSocket` 与证书校验。
- `client/ChatClient.*`、顶层 `CMakeLists.txt`：CLI TLS（若保持公网 CLI 能力）。
- 一个仅用于本地/测试的 TLS 入口模板或脚本；不得填入历史云端值。
- `docs/PROTOCOL.md` 或一个简短阶段 2 报告：只记录传输兼容性和测试入口。

不要预先创建大型 Transport 框架；只有 Qt/CLI 共享逻辑确实重复时才提取小边界。

### 最小完成标准

1. 本地 TLS 入口能够转发现有 JSON-Line，后端 Muduo 仍只监听回环地址。
2. Qt 和需要公网能力的 CLI 能通过受信证书连接并完成一次登录；错误 CA、过期/错误
   主机名或明文降级必须失败，不能提供“忽略所有证书错误”开关。
3. 网关只接受环境变量中精确列出的 Origin；不可信和不符合策略的来源在 upgrade 前拒绝。
4. 现有消息协议和 WebSocket/TCP 桥接行为不改变。
5. 新增测试、受影响回归、一个加密登录冒烟通过；没有云端操作或服务器信息写入 Git。
6. 完成简短阶段报告、一次限时审查；只有阻塞问题才允许一次复查；随后原子提交。

### 必须运行的测试

- 新增 Origin 单元/集成测试：精确允许、不可信拒绝、相似前后缀拒绝、缺失 Origin 的
  既定策略、测试环境显式允许。
- `ws-gateway/` 的 `npm run check` 和 `npm test` 受影响回归。
- Qt Release 构建。
- 本地 TLS 集成：受信证书成功；错误 CA 或主机名失败；确认没有明文回退。
- 一个核心冒烟：通过加密客户端完成 `login` 并收到 `login_result`。
- `git diff --check` 和敏感信息检查。

阶段 2 不要求运行全部阶段 1 E2E、两套压测或全量备份测试；若未修改数据库，也不创建
无意义的新迁移或数据库备份。

### 可以推迟到后续阶段

- 活跃会话、改密和心跳清理由阶段 3 完成。
- 下载鉴权由阶段 5 完成；消息生命周期、房间、CI 和搜索按阶段 6—9 完成。
- 自动证书申请/轮换、证书钉扎、mTLS、TLS 压力测试和零停机远程切换不属于最小阶段 2。
- 所有真实服务器配置与部署均等待用户提供并确认新的服务器信息。

## 7. 新对话启动步骤

新 Agent 应严格按以下顺序开始：

1. 确认目录：

   ```powershell
   Set-Location -LiteralPath 'D:\desk\programming\MyProjects\ChatService'
   git rev-parse --show-toplevel
   ```

2. 检查状态并确认只存在两个预期的未跟踪文档：

   ```powershell
   git status --short --branch
   ```

3. 核对最近提交和阶段边界：

   ```powershell
   git log -5 --oneline --decorate
   git diff --name-status eecb23b89a78308ae34d4986c0bf4d2d7fc58248..HEAD
   ```

4. 阅读本文件，然后阅读阶段 1 报告：

   ```powershell
   Get-Content docs/learning/CODEX_HANDOFF.md -Encoding UTF8
   Get-Content docs/learning/phases/PHASE_01_REPORT.md -Encoding UTF8
   ```

5. 阅读真实架构、协议和决策边界：

   ```powershell
   Get-Content docs/learning/PROJECT_ARCHITECTURE.md -Encoding UTF8
   Get-Content docs/PROTOCOL.md -Encoding UTF8
   Get-Content docs/COMMERCIALIZATION_DECISIONS.md -Encoding UTF8
   Get-Content docs/learning/PHASE_EXECUTION_POLICY.md -Encoding UTF8
   Get-Content deploy/TARGET_STATUS.md -Encoding UTF8
   ```

6. 对照阶段 2 范围，只读检查 `ws-gateway/config.js`、`server.js`、Qt/CLI 网络类和相关
   测试；不得先改代码。
7. 先处理本交接文档是否提交的问题，但绝不能暂存用户的学习路线文件。
8. 明确阶段 2 的最小测试矩阵后开始实现；实现完自动按快速推进模式继续，不等待逐阶段确认。

### Suggested skills

- `$implement`：按本交接中已经固定的阶段 2 范围实施，避免重新规划九阶段。
- `$tdd`：先写 Origin 精确匹配和 TLS 失败路径的小测试，再完成实现。
- 如确实需要抽取传输边界，可短暂使用 `$codebase-design`；不要借此扩大为全项目重构。
- 不需要重新运行 `$grill-me`，商业化功能取舍已经记录在
  `docs/COMMERCIALIZATION_DECISIONS.md`。

## 交接结论

仓库中的阶段 1 是可运行、已测试并已提交的认证聊天基线。阶段 2 没有开始；当前没有
运行中的 ChatService 测试服务，也没有未提交代码。新对话应先检查本未提交交接文件，
继续保护用户的学习路线文档，并只从“传输安全”的最小闭环开始。
