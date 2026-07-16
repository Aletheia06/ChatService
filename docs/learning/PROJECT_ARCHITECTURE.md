# ChatService 项目架构

本文只描述仓库中已经存在的实现。商业化备忘录中尚未完成的搜索功能标记为“规划”，
不能据此认为已经可用。

## 1. 运行拓扑

```mermaid
flowchart LR
  Qt["Qt 客户端"] -->|"TCP JSON-Line"| Server["C++ chat_server"]
  CLI["CLI / 压测客户端"] -->|"TCP JSON-Line"| Server
  Browser["Web 客户端"] -->|"WebSocket JSON"| Gateway["Node ws-gateway"]
  Browser -->|"HTTP multipart"| Gateway
  Gateway -->|"TCP JSON-Line + 内部上传密钥"| Server
  Gateway -->|"文件字节"| Uploads["上传目录"]
  Server --> SQLite["SQLite 数据库"]
```

- `chat_server` 是业务与持久化的权威来源。
- `ws-gateway` 只做 WebSocket/TCP 桥接和 HTTP 文件接收，不保存用户会话状态。
- Qt、CLI 直接连接 TCP 服务；浏览器经网关连接。
- 生产形态模板由 Nginx 提供静态页面并反代 `/ws`；本阶段刻意不暴露
  `/api/upload` 与 `/uploads/`，上传只在回环测试网关验证。
- 当前公网原生 TCP TLS 仍是规划；本阶段不得把明文端口描述成安全生产入口。

## 2. 目录与模块职责

| 路径 | 已实现职责 |
|---|---|
| `common/` | JSON 解析/编码、命令行协议解析、编译期配置常量 |
| `server/main.cc` | 参数解析、异步日志、EventLoop 和 ChatServer 启动 |
| `server/ChatServer.*` | 网络回调、业务入口、响应/事件组装和跨模块协调 |
| `server/ChatSession.*` | 每条 TCP 连接的认证状态与请求类型分发 |
| `server/ChatStorage.*` | SQLite 连接、迁移、预处理语句、房间成员权威状态和持久化查询 |
| `server/security/` | PBKDF2 密码哈希、随机令牌和令牌摘要 |
| `server/services/AuthService.*` | 注册、密码登录、令牌恢复和注销 |
| `server/services/FriendService.*` | 好友领域操作的薄服务边界 |
| `server/UserManager.*` | 在线用户名到多条连接的内存映射 |
| `server/CallManager.*` | 一对一通话信令状态机 |
| `server/ServerMetrics.*` | 连接数、消息数和延迟的进程内统计 |
| `client/` | 命令行 TCP 客户端 |
| `qt-client/` | Qt 桌面客户端；直接 TCP 连接 |
| `web-client/` | 浏览器界面、会话状态、好友/房间/消息/通话交互 |
| `ws-gateway/` | WebSocket 桥接、上传校验、临时文件与最终文件管理 |
| `storage/migrations/` | 可阅读的迁移说明；运行时迁移仍由 `ChatStorage::migrate` 执行 |
| `tests/` | 配置、协议、通话、认证/存储和 TCP 端到端测试 |
| `.github/workflows/ci.yml` | 独立 Ubuntu C++/CTest、Qt 构建与网关常规测试；不部署或压测 |
| `deploy/` | systemd、PM2、Nginx 与分阶段部署说明模板 |
| `tools/`、`stress-test/` | 数据库备份、C++ 压测客户端和 Python 压测矩阵 |

这是模块化单体，不是分布式微服务。`AuthService` 与 `FriendService` 已形成边界，
其余业务仍主要由 `ChatServer` 编排，后续应按真实复杂度逐步拆分。

## 3. 服务端启动流程

1. `server/main.cc::main` 解析 `--db`、`--dump-history` 和环境变量。
2. 创建并启动 `muduo::AsyncLogging`，将 Muduo 日志输出接到异步日志器。
3. 创建 `muduo::net::EventLoop`、监听地址和 `ChatServer`。
4. `ChatServer::initStorage` 调用 `ChatStorage::init`。
5. `ChatStorage::init` 打开 SQLite，设置 WAL、同步级别、忙等待和外键，再调用
   `ChatStorage::migrate`。
6. 迁移先比较 `PRAGMA user_version` 和 `schema_migrations`；发现高于代码支持的版本
   就拒绝启动，避免旧二进制误改新 schema。
7. 迁移使用 `BEGIN IMMEDIATE`；任一建表、加列或建索引失败时回滚。
8. `ChatServer::start` 启动 `muduo::net::TcpServer`，随后主线程进入
   `EventLoop::loop`。

数据库初始化失败时，服务不会继续监听。这避免在未知 schema 上提供部分功能。

## 4. 网络消息主链路

```mermaid
sequenceDiagram
  participant C as 客户端
  participant T as muduo::TcpConnection
  participant B as muduo::Buffer
  participant S as ChatServer
  participant CS as ChatSession
  participant D as 业务模块/存储

  C->>T: JSON + "\\n"
  T->>S: onMessage(connection, buffer, time)
  S->>B: 查找完整换行帧
  S->>S: parseJsonObject
  S->>CS: handleRequest(request)
  CS->>S: 按 type 调用真实处理函数
  S->>D: Auth/Friend/User/Room/Call/Storage
  D-->>S: 结果或错误
  S-->>T: makeJsonLine / 结构化响应
  T-->>C: JSON + "\\n"
```

- `ChatServer::onConnection` 为新连接创建 `std::shared_ptr<ChatSession>`，并放入
  `TcpConnection` 的 context。
- `ChatServer::onMessage` 处理粘包/半包：只消费完整换行帧，剩余字节留在
  `muduo::Buffer` 中。
- 单条未完成请求超过上限时返回错误并强制断开。
- `ChatSession::handleRequest` 是协议分发入口；未知类型返回统一 `error`。

## 5. 用户、会话与连接状态

注册链路：

`ChatSession::handleRequest(register)` → `ChatServer::registerUser` →
`AuthService::registerUser` → `PasswordHasher::hashPassword` →
`ChatStorage::createUser`。

登录链路：

`login` → `ChatServer::login` → `AuthService::verifyCredentials` → 查询用户 →
恒定时间比较 PBKDF2 结果 → `UserManager::login` 先绑定在线连接 →
`AuthService::createSession` 生成 32 字节随机令牌并只保存 SHA-256 摘要 →
`ChatSession::setAuthenticated`。如果令牌持久化失败，`ChatServer::login` 会从
`UserManager` 回滚该连接，因此不会留下“登录响应失败但数据库令牌仍有效”的会话。

三种状态不要混淆：

- `sessions` 表表示尚未过期/撤销的认证凭据。
- `ChatSession` 表示一条当前 TCP 连接及其绑定用户、原始令牌。
- `UserManager` 表示当前进程中用户的在线连接集合。

断线只删除在线连接，不撤销数据库令牌，因此客户端可以重新连接后发送
`authenticate`。显式 `logout` 先在数据库撤销当前令牌；若撤销写入失败，返回错误并
保留当前认证/在线状态，避免“响应成功但令牌仍有效”。多设备允许同一用户名对应多条连接，
只有第一条连接加入时广播上线，最后一条连接离开时广播离线。

## 6. 好友、私聊与在线状态

- 好友关系和好友申请由 SQLite 持久化。
- 所有好友限制由服务端执行；客户端隐藏按钮不是权限边界。
- 用户名在数据库中使用 `COLLATE NOCASE`，对在线连接路由前必须使用数据库返回的
  规范用户名。
- 私聊先通过 `FriendService::areFriends`，再由 `ChatStorage::savePrivateMessage`
  持久化，最后推送在线设备并向发送者返回消息 ID。
- 私聊历史同样验证好友关系，并按时间游标分页读取。
- 好友上线/离线事件只发给已接受好友。

消息使用“发送者 + `client_message_id`”唯一约束；相同负载重试返回原消息且不再次推送，
不同负载复用同一键会被拒绝。`persistence_status=stored` 只表示 SQLite 已保存；接收端
显式发送 `message_delivered` / `message_read`，服务端按会话摘要记录设备回执并汇总给同一
账号的各设备。私聊和房间文字可保存同会话 `reply_to_message_id`；仅发送者可在服务端
时间两分钟内撤回，保留消息身份但清除可见正文/文件引用，并同步在线参与者。会话内
搜索只读取当前私聊/房间的未撤回文字消息，以消息 ID 游标分页；服务端先验证好友关系
或持久化房间成员关系，文件名和文件正文不参与搜索。

## 7. 房间与群聊

- `rooms` 和 `room_members` 是创建、加入、离开、发消息、回执/撤回授权和读取历史的
  权威来源；连接断开或服务重启不会删除成员关系。
- 房间消息写入 SQLite `messages` 前，会在同一存储事务内再次检查发送者成员关系；
  `ChatServer` 再从持久化成员快照寻找当前在线连接进行扇出。
- 创建房间不会自动加入，保持既有 `create_room` 后显式 `join` 的协议流程；空房间记录
  继续存在，之后仍可加入。
- `created_by` 只记录创建来源，不授予额外权限。所有成员地位完全平等；没有群主、
  管理员、审批、踢人或禁言功能。

## 8. 文件链路

1. 浏览器向 `POST /api/upload` 发送一个 multipart 文件和 Bearer 令牌。
2. `ws-gateway/upload.js` 先通过临时 TCP 连接发送 `validate_session`。
3. 网关校验 MIME、大小和单文件约束，以随机 UUID 生成服务端文件名。
4. 字节先写入 `.uploading` 临时文件，同时计算 SHA-256；成功后原子重命名，并再次
   `stat` 最终路径，确认它是普通文件且字节数与接收值一致。
5. 网关用 `register_file` 将元数据写入 C++ 服务和 SQLite；该内部请求必须携带与
   C++ 服务相同的 `CHATSERVICE_INTERNAL_SECRET`（至少 32 字符），普通客户端即使有
   有效用户令牌也不能直接注册文件。
6. 客户端发送 `image_message`/`file_message` 时，服务端验证好友关系与上传者，
   再持久化消息并推送元数据。

失败上传会等待当前写入结束并删除临时/最终路径；HTTP 请求中途断开或流错误会主动
终止文件/输出流后清理，不等待永远不会到来的 multipart `close`。C++ 端依赖“已通过内部密钥认证的
回环网关”提供文件存在性声明，不会跨进程再次访问网关文件系统；若同一主机或密钥已
失陷，这个最小信任边界不再成立。下载前必须用 Bearer 会话令牌申请短期授权 URL；
网关对 `/uploads/` 的 HMAC 查询进行过期时间和签名校验，Nginx 模板只把该受检路径
转发到回环网关。

文件系统与 SQLite 不是一个事务：后端明确拒绝注册时网关会删文件；但若 C++ 已提交
元数据而 HTTP 网关恰好在收到响应前超时，网关可能删掉文件并留下孤立元数据。当前
没有后台对账/孤儿清理（已明确延期），因此这仍是已知一致性风险，不能描述成强原子性。

## 9. 通话信令

WebRTC 媒体不经过 C++ 服务；服务只转发邀请、接受/拒绝、offer、answer 和 ICE。
`CallManager` 保护呼叫状态，防止同一用户同时进入冲突呼叫。通话邀请也要求好友关系。
TURN 中继当前明确延期，因此某些 NAT 环境仍可能无法建立媒体连接。

## 10. 线程、所有权与资源

- `main` 栈上创建 `EventLoop` 和 `ChatServer`；服务停止后按栈逆序销毁。
- `ChatServer` 直接拥有在线用户/通话 Manager、Storage 和 Service；Service 只保存指向
  `ChatStorage` 的非拥有指针，声明顺序保证 Storage 覆盖其使用期。
- `TcpConnection` context 持有 `shared_ptr<ChatSession>`；`ChatSession` 持有
  `TcpConnectionPtr`，连接断开时 context 被清空，释放该环。
- `ChatSession` 保存 `ChatServer*` 非拥有指针；服务器生命周期覆盖全部连接。
- Muduo 一个 base loop 接受连接，配置四个 I/O worker；回调可并发进入共享业务对象。
- `ChatSession`、`UserManager`、`CallManager` 各自保护进程内状态；房间状态不再保存在
  独立内存 Manager 中。
- `ChatStorage` 用一个 `std::mutex` 串行访问一个 SQLite 连接；设计简单但限制数据库
  并发吞吐，后续只有出现实测瓶颈时才考虑连接池。
- Node 上传使用流式写入；文件流、TCP socket、HTTP server 由事件与 `finally`
  路径关闭，失败文件由 `removeUpload` 回收。

房间与访问控制操作先持有 `ChatServer::accessControlMutex_`，再进入 `ChatStorage`
内部互斥锁；存储层不会反向调用服务器，锁顺序固定。网络扇出仍在存储方法返回后执行。

## 11. 错误处理

- 协议输入错误返回 `{"type":"error","message":"..."}`。
- 登录失败统一使用 `invalid username or password`，避免泄露用户名是否存在。
- 数据库迁移失败回滚并阻止服务启动。
- 数据库版本高于当前代码支持范围时直接拒绝启动，不尝试“降级迁移”。
- 网关解析错误返回 `gateway_error` 或 HTTP 4xx/5xx，不记录密码/令牌正文。
- 上传在后端元数据注册失败时删除文件，避免文件与数据库不一致。
- “后端已提交但响应丢失”属于模糊结果，当前只能记录风险，不能保证跨磁盘/SQLite
  原子回滚。
- 网关缺少内部上传密钥时，上传接口返回 503，文字/WebSocket 链路不受影响。
- 当前错误主要是字符串错误码；如果客户端分支继续增多，可在后续引入稳定机器码，
  但本阶段未实现。

## 12. 测试结构

- `config_test.cc`：监听地址、端口和线程配置。
- `server_metrics_test.cc`：连接/消息累计值、区间速率、平均延迟和快照重置。
- `protocol_test.cc`：CLI 命令到 JSON 的编码。
- `call_manager_test.cc`：通话状态与错误路径。
- `auth_storage_test.cc`：密码/令牌非明文、注册登录、会话、好友、消息、文件和旧库迁移。
- `e2e_protocol_test.js`：真实 TCP 服务端主链路、大小写规范化、两个独立设备令牌、
  单设备注销不影响另一设备、在线/离线扇出状态、权限回收、重复注销和令牌撤销。
- `e2e_http_upload_test.js`：缺少 `CHAT_TEST_UPLOAD_BASE` 时拒绝运行；配置后强制复用
  上述主链路并经过真实 Node HTTP 网关，避免可选分支制造错误通过。
- `ws-gateway/upload.test.js`：HTTP 上传、鉴权、内部密钥 fail-closed、大小/MIME、
  下载、请求中途断开和失败清理。
- `ws-gateway/config.test.js`：生产 PM2 配置缺少 32+ 字符共享密钥时拒绝加载。
- `ws-gateway/runtime-config.test.js`：显式非法数字配置和不一致心跳配置启动失败。
- `ci_workflow_test.js`：CI 必须覆盖 C++/CTest、Qt 和网关，且不得包含部署、SSH 或压测。
- `history_search_storage_test.cc` / `history_search_e2e_test.js`：文字过滤、字面通配符、
  分页以及好友/房间成员授权。
- `deployment_readiness_test.js`：未知目标门禁、模板去历史目标值、Nginx 路由和 PM2
  fail-closed 配置。
- `stress-test/stress_test.py`：注册/密码登录、私聊好友配对、房间与协议忠实压力链路；
  `tools/StressClient.cc` 使用测试账号和自有房间完成 C++ 烟雾压测。
- 两套压测都直接连接 8888/TCP，不经过 WebSocket/HTTP 网关；阶段 1 的结果只能证明
  TCP 协议兼容，不能据此宣称网关容量或上传并发能力。
- Qt 通过独立 CMake 工程构建；Web 客户端还缺少稳定的浏览器自动化测试套件。

## 13. 部署结构与硬边界

- `deploy/chat-server.service`：待新目标确认后渲染的 systemd token 模板。
- `deploy/ecosystem.config.cjs`：PM2 管理 Node 网关和原生 TCP TLS 入口；目标路径、
  Origin、证书和密钥缺失时拒绝加载。
- `deploy/chatservice.nginx.template`：静态页面、WebSocket、上传、授权 URL 和签名下载
  的 token 化 HTTPS 模板。
- `deploy/README.md`：先备份、测试环境迁移、回滚和生产顺序。

本阶段只在本地验证，没有修改或重启线上服务，也没有推送 Git。任何真实数据库迁移
前必须运行 `tools/backup_database.ps1` 或等价的 SQLite 在线备份并验证完整性。
部署时 systemd 与 PM2 必须从仓库外读取同一个内部上传密钥，不能写入模板或 Git；
`ecosystem.config.cjs` 会在密钥缺失或少于 32 字符时拒绝加载。SQLite `.backup` 文件是
规范恢复输入，raw/WAL/SHM 只作诊断；上传目录必须单独快照，因为数据库与文件系统
没有共同事务。备份清单的独立 SHA-256 可检查意外损坏，但不是防篡改签名。
