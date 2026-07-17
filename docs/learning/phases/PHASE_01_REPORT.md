# 阶段 01 报告：认证、好友、持久化与文件基线

> 文档状态：阶段完成审查结论为 `PASS WITH MINOR ISSUES`。此前两次 FAIL 是用户修改
> 审查规则前的中间审计，保留作问题演进证据；新的“一阶段一次、最多五分钟”规则下，
> 本阶段只保留最后一次完成审查作为提交结论。

## A. 阶段信息

- 阶段名称：审查并提交当前未提交升级，建立可运行的工程基线
- 阶段目标：把既有但未提交的账号、密码认证、会话、好友、持久化消息、文件上传及
  Qt/Web/网关适配整理为一个可构建、可测试、可学习、可回滚的本地基线。
- 本阶段不处理：TLS、WebSocket Origin 白名单、下载鉴权、心跳、会话管理页面、修改
  密码、拉黑、消息幂等/已读、房间持久化、CI、回复、撤回、搜索及所有明确延期项。
- 最终审查结论：`PASS WITH MINOR ISSUES`
- 对应 Git 提交：待阶段提交；包含本文件的 Git 对象不能自包含自己的 SHA，完整提交
  哈希将在阶段回执中记录，并可用 `git log -1 --format=%H` 查询。
- 阶段起点：`4606b8c docs: finalize message feature decisions`
- 分支：`learning-rebuild`

### 实际修改文件

- 工程与说明：`.gitignore`、`CMakeLists.txt`、`README.md`、`README.zh-CN.md`。
- 协议：`common/Protocol.h`、`common/Protocol.cc`、`docs/PROTOCOL.md`。
- 服务端：`server/ChatServer.h/.cc`、`server/ChatSession.h/.cc`、
  `server/ChatStorage.h/.cc`、`server/UserManager.h/.cc`。
- 新服务/安全模块：`server/security/PasswordHasher.h/.cc`、
  `server/services/AuthService.h/.cc`、`server/services/FriendService.h/.cc`。
- 数据库：`storage/migrations/001_identity_friends_files.sql`。
- Qt：`qt-client/README.md`、`qt-client/src/ChatClient.h/.cpp`、
  `LoginWindow.h/.cpp`、`Protocol.h/.cpp`。
- Web：`web-client/index.html`、`style.css`、`app.js`、
  `web-client/api/protocol.js`、`web-client/api/upload.js`。
- 网关：`ws-gateway/config.js`、`server.js`、`upload.js`、`upload.test.js`、
  `config.test.js`、`package.json`、`package-lock.json`。
- 测试：`tests/CMakeLists.txt`、`protocol_test.cc`、`auth_storage_test.cc`、
  `e2e_protocol_test.js`、`e2e_http_upload_test.js`。
- 压测兼容：`tools/StressClient.cc`、`stress-test/stress_test.py`、
  `stress-test/README.md`。
- 备份与部署：`tools/backup_database.ps1`、`deploy/README.md`、
  `deploy/chat-server.service`、`deploy/ecosystem.config.cjs`、
  `deploy/aletheia-chat.nginx`。
- 学习材料：`docs/learning/PROJECT_ARCHITECTURE.md`、
  `DESIGN_DECISIONS.md`、`DEBUGGING_LOG.md`、`KNOWLEDGE_MAP.md`、
  `PHASE_EXECUTION_POLICY.md` 和本报告。

`B/` 已加入忽略规则。用户原有、未跟踪的
`docs/learning/MUDUO_FULL_STUDY_ROADMAP.md` 不属于本阶段，不得纳入提交。

## B. 完成内容

### 功能

- 增加真实用户记录和密码注册/登录，不再接受无密码用户名登录。
- 密码使用 PBKDF2-HMAC-SHA256、随机盐和 210,000 次迭代；测试直接读取数据库确认
  不含明文密码。
- 增加随机会话令牌、摘要持久化、令牌恢复和显式注销；测试确认旧令牌撤销后失效。
- 一个用户可同时绑定多条连接，好友在线状态按第一条/最后一条连接变化。
- 好友搜索、申请、接受/拒绝、删除和持久化好友列表可用。
- 私聊和文件消息必须通过服务端好友权限检查，消息先落库再推送。
- 私聊和文件确认分别报告 `persistence_status` 与 `fanout_status`，避免把异步发送尝试
  误写成设备送达或用户已读。
- SQLite 保存用户、会话、好友、文件和消息；旧消息表可幂等增量迁移。
- 高于代码支持范围的 `user_version` 或迁移版本会阻止旧服务启动。
- 浏览器通过 HTTP 上传文件，网关校验令牌、MIME 和大小，流式落盘并用独立内部密钥
  调用元数据注册；注册前还会核对最终普通文件和精确字节数。有效用户令牌本身不能
  伪造上传记录。
- Qt 与 Web 已迁移到注册/密码登录；既有 WebRTC 信令保留并回归。

### 修复

- 修复混合大小写目标用户名导致好友申请/删除事件无法路由到在线连接的问题。
- 修复超限上传返回失败后遗留 `.uploading` 临时文件的问题。
- 修复客户端在 multipart 上传中途断开时，解析器永远不结束并遗留临时文件的问题。
- 修复登录在连接绑定失败前先持久化令牌、可能留下半成功会话的问题。
- 修复显式注销忽略令牌撤销写入失败、仍清理连接并返回成功的问题。
- 修复认证/好友权限升级后 C++ 与 Python 压测仍使用旧登录和无好友私聊协议的问题。
- 修复备份脚本绝对 `OutputRoot` 被错误二次拼接的问题，并增加机器可读 manifest。
- 修正文档中无密码登录示例和不可复现的历史备份目录陈述。
- 将 ChatService 业务构建标准从 C++11 提升到 C++17；Muduo 自身仍保留上游 C++11
  编译参数。
- 忽略本机 `B/` 构建目录，避免误提交构建产物。

### 测试

- 新增认证/存储测试，覆盖密码和令牌非明文、登录失败、禁用用户、会话、好友、
  文本/文件历史、旧 schema 迁移及未来版本拒绝。
- 新增真实 TCP 端到端测试，覆盖注册、错误密码、登录、好友、断线恢复、私聊、文件、
  通话、大小写规范化、伪造文件注册拒绝、多设备首上线/末离线、删除好友、权限回收、
  重复注销和旧令牌拒绝。
- 扩展网关上传测试，覆盖成功图片/文本、下载、不支持 MIME、超限、缺令牌、错误令牌
  中途断开及失败无残留，并验证缺少内部密钥时上传接口返回 503、生产 PM2 配置拒绝加载。
- 用真实 Node 网关与 C++ 服务跑通 multipart HTTP 上传、落盘、元数据注册、下载字节
  比对及文件消息；专用测试缺少 HTTP 地址时必须失败，不能回退为 TCP 伪通过。用两套
  直接 TCP 压测工具完成最小兼容烟雾，但不据此宣称网关容量。
- 保留配置、协议和通话状态机回归测试，并实际构建 Qt Release。

### 文档与配置

- `docs/PROTOCOL.md` 记录真实协议、旧格式和客户端迁移影响。
- README 与部署说明强调本地/测试环境、备份先行、分阶段部署和回滚。
- 生产形态 Nginx 模板刻意不暴露尚无下载鉴权的上传/下载路由；PM2 缺少共享密钥时
  安全失败。
- 架构、设计决策、调试记录和知识地图与当前代码同步。

## C. 实现过程

1. 只读检查分支、最近提交、33 个已修改跟踪文件、全部未跟踪文件、构建目录和端口，
   明确 `B/` 与用户学习路线不属于阶段提交。
2. 阅读服务启动、连接 context、协议分发、认证/好友服务、SQLite 事务、上传流、Qt/Web
   适配和部署模板，画出状态和所有权边界。
3. 先跑修改前基线：C++17 手工全量编译、四个 C++ 测试、Qt、网关和 TCP E2E 均通过。
4. 对数据库大小写规则与在线 map 做交叉检查，编写混合大小写 E2E 断言；测试先红，
   再让存储层返回规范目标用户名并修正事件路由，测试转绿。
5. 对上传失败资源所有权做检查，增加目录精确断言；测试先发现 `.uploading` 残留，
   再让 `receiveUpload::fail` 在 reject 前等待并清理，测试转绿。
6. 用测试 SQLite 数据库实际执行备份脚本，检查生成副本完整性和测试数据。
7. 启动本地 C++/网关/静态页面进行浏览器烟雾：注册和自动密码登录进入主界面成功；
   Logout UI 自动化未完成，协议注销与令牌撤销则由 E2E 验证通过。
8. 第 1 轮独立审查给出 FAIL：指出文件元数据可伪造、登录半成功会话、迁移版本、
   多设备/消息语义、公开下载风险和 HTTP 集成证据不足。
9. 加入最小内部网关密钥，把登录拆为验证/创建会话并调整副作用顺序，拒绝未来 schema，
   扩展多设备、重复注销与真实 HTTP 网关 E2E。
10. 自检时继续发现两套压测工具已被新认证和好友权限破坏；修复其测试账号和好友/房间
    准备链路，并执行 2 用户真实烟雾。
11. 同步协议、部署、架构、决策、调试和学习证据，进行全量复跑与第 2 轮复审。
12. 第 2 轮仍给出 FAIL：指出 HTTP 分支可选、PM2 密钥注入无硬门禁，并要求补强双令牌
    注销、消息确认语义、公开下载边界、文件存在性、备份与压测证据范围。
13. 增加不可静默降级的 HTTP E2E 入口、PM2 配置测试和启动门禁；双设备分别登录获得
    两个令牌，注销 A 后验证 B 仍有效；为在线/离线扇出增加结构化状态和真实断言。
14. 网关发布后核对最终文件，生产 Nginx 模板移除上传/下载路由；备份明确规范
    `.backup`、单独文件快照与独立清单摘要；全量复跑后进入第 3 轮最终审查。
15. 最终审查并行自检用原始 HTTP socket 发送部分 multipart 后断开，稳定复现
    `.uploading` 残留；暂停审查结论，增加流中断清理和回归测试。首版修复误伤 MIME
    拒绝响应，进一步拆分“连接中断”和“普通校验失败”策略，最终两条路径同时通过。
16. 继续检查失败返回值时发现 `ChatServer::logout` 忽略数据库撤销结果；改为先撤销令牌，
    成功后才移除在线连接和清理 `ChatSession`。测试用 SQLite trigger 稳定制造撤销失败，
    证明失败会向上传播且令牌仍可认证；删除 trigger 后撤销成功并失效。

### 真正遇到的问题

- WSL 缺少完整 CMake/Boost/SQLite 开发包，改用可复现的 C++17 手工构建验证；没有
  通过删测试或降低断言绕过。
- 多次独立 WSL 调用之间 `/tmp` 对象目录不稳定，改用被忽略的 `build-wsl/`。
- Windows 监听表不展示 WSL 内部端口，改用真实 TCP 连接而非进程表判断可达性。
- 静态服务器没有 Nginx `/ws` 反代，通过页面已有 Advanced Settings 指向 9000。
- 正式审查从信任边界而非 HTTP 状态反查，发现“用户已认证”不等于“文件已落盘”。
- 非 UI 客户端没有随登录协议升级，最小压测烟雾比静态阅读更早暴露兼容失配。
- SQLite WAL 检查点会改变主文件物理哈希；备份正确性应验证逻辑完整性和规范副本，
  不能要求源文件逐字节不变。
- 上传连接中断不会产生 multipart `close`；资源清理不能只绑定正常解析结束事件。

详细现象、假设和验证见 `docs/learning/DEBUGGING_LOG.md`。

## D. 核心调用链

### 注册与密码登录

```mermaid
flowchart TD
  Client["Qt/Web/CLI 请求"] --> OnMessage["ChatServer::onMessage"]
  OnMessage --> Parse["parseJsonObject"]
  Parse --> Dispatch["ChatSession::handleRequest"]
  Dispatch --> Register["ChatServer::registerUser"]
  Dispatch --> Login["ChatServer::login"]
  Register --> AuthRegister["AuthService::registerUser"]
  AuthRegister --> Hash["PasswordHasher::hashPassword"]
  Hash --> CreateUser["ChatStorage::createUser"]
  Login --> VerifyCredentials["AuthService::verifyCredentials"]
  VerifyCredentials --> FindUser["ChatStorage::findUserByUsername"]
  VerifyCredentials --> Verify["PasswordHasher::verifyPassword"]
  VerifyCredentials --> Online["UserManager::login"]
  Online --> CreateSession["AuthService::createSession"]
  CreateSession --> SessionRow["ChatStorage::createSession"]
  SessionRow --> State["ChatSession::setAuthenticated"]
  CreateSession -.->|"失败时补偿"| Rollback["UserManager::logout"]
```

真实入口文件：`server/ChatServer.cc`、`server/ChatSession.cc`、
`server/services/AuthService.cc`、`server/security/PasswordHasher.cc` 和
`server/ChatStorage.cc`。

### 好友与私聊

`send_friend_request` → `ChatSession::handleRequest` →
`ChatServer::sendFriendRequest` → `FriendService::sendRequest` →
`ChatStorage::createFriendRequest` → 返回规范 `toUsername` →
`ChatServer::sendToUser`。

接受后，`ChatStorage::respondToFriendRequest` 在同一事务中更新申请并插入好友关系。
私聊入口 `ChatServer::sendPrivate` 再次查询规范目标、检查 `areFriends`、保存消息，最后
向目标全部连接推送并向发送者确认消息 ID、`persistence_status` 与 `fanout_status`。

### 文件上传

浏览器 `web-client/api/upload.js` → `POST /api/upload` →
`ws-gateway/upload.js::handleUpload` → `requestBackend(validate_session)` →
`receiveUpload` 流式临时文件 → 原子重命名 → `stat` 最终普通文件和字节数 →
`requestBackend(register_file + internal_secret)` →
`ChatServer::registerFile` 恒定时间校验网关密钥 →
`ChatStorage::saveFile` → HTTP 201 元数据响应。

若普通 TCP 客户端只有用户令牌而没有内部密钥，调用链在 `ChatServer::registerFile`
立即返回错误；若网关自身未配置密钥，`handleUpload` 在读取请求体前返回 HTTP 503。

## E. 关键对象与生命周期

| 对象/资源 | 创建与持有 | 生命周期/销毁 | 跨线程与风险 |
|---|---|---|---|
| `ChatServer` | `main` 栈对象 | EventLoop 结束后析构 | Manager/Storage 被 worker 共享 |
| `ChatSession` | 连接建立时 `make_shared`，存于 connection context | 断线清 context 后释放 | 认证字符串用 Muduo mutex |
| `TcpConnectionPtr` | Muduo 创建，Session/Manager 暂时共享 | 断线并移除 Manager 后释放 | 发送由 Muduo 处理线程归属 |
| `AuthService/FriendService` | `ChatServer` 成员 | 随 Server 析构 | 非拥有 `ChatStorage*`，Storage 生命周期覆盖 |
| `ChatStorage`/`sqlite3*` | Server 成员，`init` 打开 | 析构 `close` | 一个 `std::mutex` 串行全部 DB 操作 |
| 在线连接 map | `UserManager` 成员 | Server 生命周期 | mutex 保护；返回连接副本后不持锁发送 |
| 上传 socket | `requestBackend` 创建 | 成功、错误、超时或 close 时完成 | 每个 HTTP 校验/注册独立 TCP 连接 |
| 临时上传文件 | `receiveUpload` 创建 | 成功重命名；失败由 `removeUpload` 删除 | 背压期间流仍活跃，fail 等待 settle 后清理 |
| 内部上传密钥 | 进程环境创建，Server/Gateway 各自读取副本 | 进程生命周期；不入库、不提交 | 只在回环 TCP 注册请求使用；泄露后需轮换两端 |

`ChatSession` 中的 `ChatServer*` 是非拥有指针；Server 必须比连接活得久。当前启动/停止
结构满足这一条件。没有跨模块嵌套锁，未发现明显死锁路径。

## F. 设计决策

### 模块化单体

- 当前选择：Service/Manager/Storage 作为进程内边界。
- 原因：保持直接调用链、单机部署和可调试性。
- 代价：`ChatServer` 仍较大，需要在后续阶段谨慎继续下沉职责。

### PBKDF2 与令牌摘要

- 当前选择：PBKDF2 210,000 次；数据库只存会话 SHA-256 摘要。
- 原因：不存明文，复用 OpenSSL，并遵守低配服务器上暂缓 Argon2id 的用户决策。
- 代价：PBKDF2 抗 GPU 性能弱于 Argon2id；升级条件已记录。

### 单 SQLite 连接

- 当前选择：一个连接加 mutex，事务处理跨表一致性。
- 原因：所有权和并发语义清晰，满足当前规模。
- 代价：数据库写入会串行；只有压测证明瓶颈后才考虑连接池。

### HTTP 文件与 JSON 元数据分离

- 当前选择：网关流式接收二进制，聊天协议只引用 `file_id`。
- 原因：避免 Base64 放大和大帧阻塞消息链路。
- 额外边界：`register_file` 同时要求用户令牌和 32+ 字符内部网关密钥。
- 代价：需要协调磁盘与数据库两种资源并安全分发/轮换密钥；当前下载鉴权尚未实施。
- 已知风险：若 SQLite 已提交但网关没收到响应，文件清理可能与元数据不一致；已延期的
  后台对账/孤儿清理完成前，这条链路不是跨资源原子事务。

### 登录副作用顺序

- 当前选择：先验证密码并绑定 `UserManager`，再创建数据库令牌；后一步失败则回滚 map。
- 原因：连接绑定失败时不应先留下客户端永远拿不到的有效会话。
- 代价：这仍是补偿式跨资源流程而非 ACID 事务，但每个失败点都有明确状态结果。

### 持久化与实时扇出分开报告

- 当前选择：确认中固定返回 `persistence_status=stored`，另用 `fanout_status` 表示已调用
  异步发送或当时无目标连接。
- 原因：服务端目前没有 socket ACK、设备送达或已读证据，不能把 `sent` 文本扩张解释。
- 代价：旧文本字段暂时保留兼容，客户端应迁移到结构化字段；未来送达/已读需新增状态。

### 测试环境与生产暴露边界

- 当前选择：真实 HTTP 功能只在回环网关验证；生产 Nginx 模板不提供上传/下载路由，
  PM2 缺少内部密钥时拒绝加载。
- 原因：下载鉴权尚未实现，阶段 1 又明确禁止线上部署。
- 代价：这套生产形态模板中的 Web 文件功能暂不可用，必须等后续下载鉴权阶段完成。

### 协议兼容性

- 旧格式：`{"type":"login","username":"alice"}`。
- 新格式：`{"type":"login","username":"alice","password":"..."}`，并新增
  `register`、`authenticate`、`logout`、好友、历史和文件消息类型。
- 兼容影响：无密码旧客户端不能继续登录，这是有意消除安全旁路。
- 调整：Qt、Web、CLI 解析和协议文档在同一阶段同步；服务端保留已有通话类型。

完整决策见 `docs/learning/DESIGN_DECISIONS.md`。

## G. 测试证据

### 环境

- Windows 11 / PowerShell，Node.js `v24.15.0`，npm `11.12.1`，CMake `4.3.3`。
- WSL2 Ubuntu，G++ `13.3.0`。
- Qt 使用已有 `build-qt-client` 的 MinGW Release 配置。
- 所有数据库为测试文件或 `/tmp` 临时库；没有连接或修改生产数据库。

### 已实际执行并通过

1. Qt：`cmake --build build-qt-client --config Release`，100% 完成。
2. 网关：在 `ws-gateway/` 执行 `npm run check`、`npm test` 与
   `npm audit --omit=dev`，上传/中断清理、缺密钥 fail-closed、生产配置门禁 3/3 通过，
   0 个已知依赖漏洞。
3. C++17 编译：对下列 13 个源文件逐个执行：

   ```text
   wsl.exe --cd /mnt/d/desk/programming/MyProjects/ChatService \
     g++ -std=c++17 -Wall -Wextra -I. -Imuduo \
     -I/mnt/c/Users/Liang/anaconda3/Library/include \
     -c <source> -o build-wsl/phase1-final/<object>
   ```

   源文件为 `Json.cc`、`Protocol.cc`、`CallManager.cc`、`ChatServer.cc`、
   `ChatSession.cc`、`ChatStorage.cc`、`RoomManager.cc`、`ServerMetrics.cc`、
   `UserManager.cc`、`PasswordHasher.cc`、`AuthService.cc`、`FriendService.cc`、
   `main.cc`。`ChatStorage.cc` 额外使用 `-DSQLITE_EXPORTS` 兼容本机 Conda 头。

4. 服务端链接：

   ```text
   g++ <13 objects> build-wsl/muduo/lib/libmuduo_net.a \
     build-wsl/muduo/lib/libmuduo_base.a \
     /usr/lib/x86_64-linux-gnu/libsqlite3.so.0 \
     -lcrypto -lpthread -lrt -o build-wsl/phase1-final/chat_server_phase1
   ```

5. 额外编译 `client/ChatClient.cc + client/main.cc`、`tools/StressClient.cc` 和四个
   测试源文件；最终从头编译 20 个翻译单元，链接服务端、CLI、压测客户端和四个测试。
6. C++ 测试：`chat_config_test_phase1`、`chat_protocol_test_phase1`、
   `chat_call_manager_test_phase1`、`chat_auth_storage_test_phase1` 均退出 0；认证/存储测试
   还确认高 `user_version` 与高迁移表版本均被拒绝，并用触发器覆盖会话撤销写失败、
   失败令牌保持有效和重试后撤销成功。
7. TCP E2E：用 32+ 字符测试内部密钥临时启动服务并执行
   `node tests\e2e_protocol_test.js`；验证两个独立 Alice 令牌、注销设备 A 后设备 B
   继续有效、首上线/末离线、在线 `fanout_status=attempted`、离线
   `not_attempted_no_connection`、恢复和双令牌最终撤销，输出通过。
8. HTTP 集成 E2E：先清空地址运行 `node tests\e2e_http_upload_test.js`，确认以退出码 2
   拒绝；再同时启动真实 `chat_server` 和 `ws-gateway/server.js`，设置
   `CHAT_TEST_UPLOAD_BASE=http://127.0.0.1:9000` 运行同一专用命令。multipart 上传后目录
   恰有一个最终文件、无 `.uploading`，元数据落库、下载 4 字节比对和文件消息均通过。
9. 压测兼容：C++ `stress_client_phase1 --clients 2 --duration 1` 得到 2 次发送/2 次
   接收；Python private 模式为 4/4 投递，room 模式为 8/8 投递，均 0 setup failure、
   0 unexpected disconnect、0 loss。它们都直连 8888，不是网关压力证据。
10. 备份：对 HTTP E2E 测试库以绝对 `OutputRoot` 执行
   `tools\backup_database.ps1`。源库与规范 `.backup` 的 `PRAGMA integrity_check` 均为
   `ok`，用户/消息计数同为 `2,2`；manifest 内 2 个数据文件哈希匹配，独立
   `manifest.sha256` 为
   `9EFC2600EFAD2A384C9BD8EA936FDCE6A634658B643FA619C363D86AD86EB91C`。
11. 浏览器烟雾：本地 8080/9000/8888 栈完成注册、自动密码登录和主界面进入。
12. 静态检查：`node --check` 两个 E2E、`python -m py_compile` 两个压测脚本和
    `git diff --check` 均退出 0；测试后 8888/9000 端口均确认关闭。

### 红/绿证据

- 大小写测试先得到 `actual BOB_xxx / expected bob_xxx`，接收方随后超时；修复后完整
  E2E 通过。
- 超限上传测试先列出三个文件（其中一个 `.uploading`）而期望两个；修复后网关测试通过。
- 中断上传实验先稳定留下一个 `.uploading`；首版强制销毁方案又使 MIME 拒绝测试失败；
  按失败类型拆分流策略后，中断无残留且原有 400 响应回归通过。
- 首轮审查先证明有效用户令牌可直接伪造 `register_file`；修复后同一伪造请求被拒绝，
  只有携带内部密钥的真实网关 HTTP 链路可注册。
- 会话撤销触发器使 `AuthService::logout` 先返回 false，令牌仍可认证；移除故障后同一
  令牌撤销成功且认证失败，证明错误没有被吞掉。
- 压测兼容检查先静态确认两套工具仍使用无密码登录/无好友私聊；修复后真实 2 用户
  烟雾产生完整投递证据。

### 未覆盖/限制

- 当前 WSL 缺标准开发包，尚未在干净 Linux 环境执行顶层 `cmake`/`ctest`；手工构建
  覆盖业务源和测试，但 CI 阶段仍必须补标准构建。
- 内置浏览器 Logout 点击没有触发事件，协议注销已验证，UI 需人工复核。
- 未执行长期压力、网络抖动、磁盘写满、SQLite I/O 错误和生产 Nginx 验证；当前压测
  仅直连 TCP，不能外推 WebSocket 网关或上传吞吐。
- 未覆盖“元数据已提交但网关响应丢失”的模糊上传结果；可能产生孤立元数据，风险已
  写入架构/决策文档，后台对账按商业备忘录延期。
- 网关下载接口本身仍无鉴权，但生产 Nginx 模板已不暴露它；端口 9000 必须保持私有，
  后续下载鉴权阶段完成前不能上传敏感生产文件。
- 本阶段明确不部署线上。

第 3 轮最终独立审查若仍发现阻塞问题，本阶段必须停止且不得提交；若要求改代码，必须
在提交前再次执行受影响测试，不能增加第 4 轮正式审查伪造通过。

### 实现者自检（第 3 轮最终审查前）

- 需求/范围：阶段 1 只整理并修复当前认证、好友、持久化、上传及客户端升级；未提前
  实现 TLS、下载鉴权、已读、房间持久化等后续阶段。
- 模块职责：认证细分为密码验证与会话创建；内部上传来源检查留在 C++ 业务边界，
  HTTP 流和文件生命周期留在网关；没有新增全局状态、线程或第三方依赖。
- 错误/资源：登录持久化失败回滚在线 map；注销撤销失败保持登录并返回错误；普通上传
  失败等待流 settle，中断时主动终止流，两类路径都删临时/最终文件；发布后核对普通
  文件与大小；未来 schema 拒绝启动；跨磁盘/SQLite 模糊提交风险被明确保留。
- 并发/生命周期：`UserManager` 与 `ChatStorage` 仍分别在自身锁内完成状态修改，返回后
  才发送网络事件；内部密钥是 Server 成员，不跨对象悬空；未发现新增嵌套锁。
- 测试：当前代码从头重新编译服务端、CLI、C++ 压测和四个测试；Qt、网关 3/3、
  强制 TCP/HTTP E2E、两类 Python 压测烟雾及备份均有实际结果。
- 文档/仓库卫生：协议、部署、架构、决策、调试、知识地图与报告已同步；secret 扫描
  只命中占位符/测试值；无构建产物、日志、数据库或密钥进入跟踪列表。
- 用户文件：`docs/learning/MUDUO_FULL_STUDY_ROADMAP.md` 保持未跟踪，明确排除提交。

## H. 审查记录

### 历史中间审计 1（旧规则）

- 结论：`FAIL`
- 阻塞问题：
  1. `register_file` 只有用户令牌和客户端可伪造的元数据，无法证明真实上传存在。
  2. 登录先持久化新会话再绑定在线连接，绑定失败会遗留仍有效的半成功会话。
- 重要问题：迁移未拒绝未来版本；多设备实时同步语义没有写清；`sent`/离线保存不等于
  送达；公开下载风险需明确；E2E 绕过真实 HTTP 网关。
- 一般问题：Logout UI 自动化缺口继续保留；异常断线是否撤销令牌需要明确记录；补充
  多设备与重复注销测试。
- 做得合理的部分：密码/令牌非明文、好友权限服务端执行、迁移事务、上传失败清理、
  大小写规范路由及现有单元/E2E 方向有充分依据。
- 已修复：
  - `ChatServer::registerFile` + `ws-gateway/upload.js` 增加仓库外内部密钥和 fail-closed；
  - `AuthService` 拆分验证/建会话，`ChatServer::login` 调整顺序并回滚；
  - `ChatStorage::migrate` 拒绝两种未来版本标记；
  - E2E 增加伪造拒绝、多设备、重复注销和真实 HTTP 上传；
  - 协议/架构/部署文档明确消息确认、发送者其他设备、异常断线和公开下载局限。

### 历史中间审计 2（旧规则）

- 结论：`FAIL`
- 阻塞问题：
  1. HTTP 上传仍只是 `e2e_protocol_test.js` 的可选分支，默认命令可以不经过网关却通过。
  2. PM2 配置没有保证与 systemd 注入同一个内部密钥，也没有缺失时的可执行门禁。
- 重要问题：缺少“设备 A 注销、设备 B 令牌仍有效”的明确测试；`sent/saved` 容易误解；
  Nginx 暴露公开下载；数据库/上传目录不共享事务且备份范围易混；网关注册前未复查
  最终文件；现有压力结果只覆盖直接 TCP。
- 一般问题：raw/WAL/SHM 不是规范恢复集；清单未覆盖自身；本地默认 CORS `*`、单连接
  SQLite、Logout UI 缺口与迁移版本聚合方式需如实记录。
- 做得合理的部分：首轮两个阻塞问题的信任边界和登录副作用修复有效，未来 schema
  拒绝、基础多设备语义和真实 HTTP 手工证据方向正确。
- 已修复或收敛：
  - 新增缺地址即失败的 `e2e_http_upload_test.js`，真实栈专用命令通过；
  - PM2 配置缺密钥拒绝加载，部署显式 source 同一环境文件并由 `config.test.js` 验证；
  - E2E 使用两个独立登录令牌，验证 A 注销不影响 B、A 令牌失效、B 可断线恢复；
  - 私聊/文件确认增加持久化与扇出结构字段，在线/离线两条路径均有真实断言；
  - 网关在元数据注册前检查最终普通文件和大小；生产 Nginx 模板移除上传/下载路由；
  - `.backup` 明确为规范恢复输入，上传目录另行快照，清单增加独立摘要；
  - 直接 TCP 压测不再被描述成网关或上传容量，跨资源模糊提交保留为已知限制。

### 阶段完成审查（新规则下唯一一次）

- 时限：严格少于 5 分钟；只读检查，未修改工作区。
- 结论：`PASS WITH MINOR ISSUES`
- 阻塞问题：无。
- 重要问题：无。
- 一般问题：
  1. Web Logout UI 自动化仍未验证，协议级注销已经覆盖。
  2. 尚未在干净 Linux 环境执行标准顶层 CMake/CTest；现有手工全量编译不能冒充 CI。
  3. 元数据已提交但网关响应丢失时仍有跨文件系统/SQLite 模糊结果。
  4. 网关下载接口本身仍无鉴权，但 Nginx 模板未暴露，且本阶段禁止生产部署。
- 做得合理：认证/注销失败语义、未来 schema 拒绝、双令牌多设备、强制 HTTP、上传
  中断清理、PM2 密钥门禁、规范备份、消息确认字段和压测范围均与代码/证据一致。
- 最终意见：现有缺口均为已声明的一般限制，不阻止本阶段提交。

从本审查起，后续阶段执行 `docs/learning/PHASE_EXECUTION_POLICY.md`：每阶段只调用一个
审查 Agent，硬上限 5 分钟，不再循环复审。

## I. 五分钟代码导览

1. 先看 `docs/PROTOCOL.md`，知道 `register/login/authenticate/logout` 的输入输出。
2. 看 `server/ChatSession.cc::handleRequest`，它是最清楚的协议目录。
3. 从 `server/ChatServer.cc::login` 进入，依次追到
   `AuthService::verifyCredentials`、`PasswordHasher::verifyPassword`、
   `UserManager::login`、`AuthService::createSession` 和失败回滚。
4. 再看 `server/UserManager.cc`，理解“有效令牌”“当前连接”“在线用户”不是同一状态。
5. 好友链路从 `ChatServer::sendFriendRequest` 追到
   `ChatStorage::createFriendRequest`，重点看规范用户名。
6. 文件链路先看 `ws-gateway/upload.js::handleUpload`，再看 `receiveUpload` 和
   `ChatServer::registerFile`。

推荐断点：

- `ChatServer::onMessage`：观察一条 JSON-Line 如何从 Buffer 被取出。
- `ChatSession::handleRequest`：观察 type 分发。
- `AuthService::verifyCredentials`：观察用户查询与密码验证。
- `ChatServer::login` 的 `UserManager::login` 前后：观察连接绑定、令牌创建与补偿顺序。
- `ChatStorage::migrate` 的版本检查：观察旧代码为什么拒绝未来 schema。
- `ChatStorage::respondToFriendRequest`：观察事务。
- `receiveUpload` 的 `file.on('end')` 和 `fail`：观察资源成功/失败路径。

暂时不用深入：Muduo 内部 poller、OpenSSL PBKDF2 实现、Qt 绘制样式和 WebRTC 媒体 API。

## J. 从零重建路线

### 最小顺序

1. 写一个只接受一行 JSON、返回固定响应的 TCP echo；输入是字节流，输出是 JSON-Line。
2. 写 `ChatSession`，只支持 `register/login` 两个 type；先用内存用户 map。
3. 单独写 PBKDF2 小实验：同密码不同盐、正确/错误密码验证。
4. 建最小 SQLite `users` 表，实现预处理语句注册与查询。
5. 增加随机令牌和 `sessions` 表，再把令牌绑定到连接。
6. 写 `UserManager` 多连接 map，测试首上线/末离线。
7. 建好友申请/关系表，用一个事务实现接受申请。
8. 私聊先检查好友，再保存消息，再推送。
9. 最后另写 HTTP 上传服务，先临时文件、哈希和原子重命名，再接带内部凭据的元数据
   注册；先写“有效用户令牌但无内部凭据必须失败”的测试。

### 每步输入与输出

- 协议层：输入原始行，输出解析后的 `JsonObject` 或明确错误。
- 认证层：输入用户名/密码，输出用户、令牌、过期时间或统一失败。
- 会话层：输入令牌/连接，输出规范用户名与在线状态变化。
- 好友层：输入两个用户 ID，输出申请/关系状态。
- 消息层：输入发送者、目标、内容，输出持久化消息 ID。
- 上传层：输入认证 HTTP 流，输出受校验的文件元数据。

### 必须先掌握

- 类、构造/析构、引用/指针、智能指针、RAII。
- TCP 字节流、粘包/半包、Buffer 和换行帧。
- 回调、互斥锁、对象生命周期。
- SQLite 预处理语句、事务、外键和迁移。
- 哈希与密码哈希的区别、随机盐、会话令牌。

### 最容易写错

- 把一次 `read` 当成一条完整消息。
- 存明文密码或原始令牌。
- 数据库用户名比较规则与内存 map 不一致。
- 持锁时调用另一个可能加锁/发送网络的模块。
- 先推送消息再落库，导致客户端看到无法恢复的消息。
- 在文件失败路径丢失临时路径，无法清理。
- 把连接断开误当成会话撤销。
- 把用户认证误当成内部组件来源认证，允许伪造文件元数据。
- 在绑定连接前先创建数据库令牌，失败时留下跨资源半成功状态。
- 用旧二进制打开版本更高的数据库并继续“幂等”建表。

### 完成验证

每一步先写单元测试，再用两个真实 TCP 客户端做 E2E；数据库测试使用临时文件，迁移
测试从旧 schema 开始；文件测试最后精确检查目录内容，而不只检查 HTTP 状态码。

## K. 学习检查清单

以下全部默认“待用户验证”，不能因 Codex 完成实现或测试通过而自动勾选：

- [ ] 待用户验证：能解释注册和登录分别解决什么问题。
- [ ] 待用户验证：能顺着 `onMessage → handleRequest → AuthService → ChatStorage` 阅读。
- [ ] 待用户验证：能解释 User、Session、ChatSession、TcpConnection 和在线状态的区别。
- [ ] 待用户验证：能修改一个小校验并补对应测试。
- [ ] 待用户验证：能用断点定位一次登录或好友事件故障。
- [ ] 待用户验证：能写 PBKDF2 或 SQLite 事务最小实验。
- [ ] 待用户验证：能解释主要对象由谁创建、持有和释放。
- [ ] 待用户验证：能从空项目重建最小注册/登录/令牌链路。

## L. 练习任务

1. 代码阅读题：从 `ChatSession::handleRequest` 的 `authenticate` 分支开始，画出令牌
   恢复到 `UserManager` 的调用链，并说明数据库什么时候更新 `last_seen_at`。
2. 小修改题：给注册显示名增加一个你能解释的边界规则，先补失败测试，再实现；不要
   改用户名规则。
3. 调试题：故意把 `sendFriendRequest` 的事件目标改回原始 `target`，运行混合大小写
   E2E，记录第一个失败断言、三个假设和最终根因，然后恢复代码。
4. 从空文件重建题：只用 C++17 和 SQLite 写一个 100 行左右的命令行程序，支持
   `register username password` 与 `login username password`；必须随机盐、不能存明文，
   并写三条可重复测试。
