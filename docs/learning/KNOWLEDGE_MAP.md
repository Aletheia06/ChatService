# ChatService 知识地图

“出现阶段”表示该知识已经在代码中真实使用，不表示用户已经掌握。学习验收仍需用户
亲自解释、修改、调试或重建。

建议顺序：C++ 基础 → 对象/所有权 → TCP/Buffer/Codec → 回调/Reactor → 状态管理 →
持久化/事务 → 并发 → 测试/压测 → 日志/部署。

| 知识 | 项目对应文件 | 当前使用场景 | 顺序 | 出现阶段 | 以后独立重建 |
|---|---|---|---:|---|---|
| C++ 头/源分离 | `server/*.h`, `server/*.cc` | 声明接口、隐藏实现 | 1 | 既有/阶段 1 | 是 |
| 类与对象 | `ChatServer`, `ChatSession`, `ChatStorage` | 组织职责和状态 | 2 | 既有/阶段 1 | 是 |
| 构造/析构 | `ChatStorage`, `ChatServer` | 初始化依赖、关闭 DB | 3 | 阶段 1 | 是 |
| 引用与指针 | `AuthService(ChatStorage*)` | 非拥有依赖与输出参数 | 4 | 阶段 1 | 是 |
| const 正确性 | `UserManager` 查询、Service 查询 | 表达只读方法 | 5 | 阶段 1 | 是 |
| RAII | `lock_guard`, `shared_ptr`, 栈上 EventLoop | 自动释放锁和对象 | 6 | 阶段 1 | 是 |
| 智能指针 | `ChatSessionPtr`, `TcpConnectionPtr` | 连接/会话共享生命周期 | 7 | 既有/阶段 1 | 是 |
| 所有权与生命周期 | `main.cc`, `ChatServer`, `ChatSession` | Server 覆盖 Session，context 持有 Session | 8 | 阶段 1 | 是 |
| Socket/TCP | Muduo `TcpServer/TcpConnection` | 长连接双向通信 | 9 | 既有 | 是 |
| 粘包与半包 | `ChatServer::onMessage` | 按换行提取完整请求 | 10 | 既有/阶段 1 | 是 |
| Buffer | `muduo::net::Buffer` | 保留未完成帧并消费完整帧 | 11 | 既有 | 是 |
| Codec/帧协议 | `common/Json.*`, `common/Protocol.*` | JSON-Line 编解码 | 12 | 既有/阶段 1 | 是 |
| JSON 协议 | `docs/PROTOCOL.md`, `ChatSession.cc` | 请求类型和字段 | 13 | 阶段 1 | 是 |
| Dispatcher | `ChatSession::handleRequest` | type 到业务函数的分发 | 14 | 阶段 1 | 是 |
| 回调 | `ChatServer` 构造函数 | 注册连接/消息回调 | 15 | 既有 | 是 |
| `std::bind` | `ChatServer` 构造函数 | 把成员函数交给 Muduo | 16 | 既有 | 可用 lambda 重建实验 |
| Lambda | Web/Qt 回调、测试 | 事件处理与小型闭包 | 17 | 既有/阶段 1 | 是 |
| Reactor | Muduo EventLoop/TcpServer | 事件驱动网络 I/O | 18 | 既有 | 是，先做 echo |
| Muduo 线程模型 | `setThreadNum`, callbacks | base loop + I/O worker | 19 | 既有/阶段 1 | 是 |
| 互斥锁 | `UserManager`, `ChatStorage` | 保护共享 map/SQLite 连接 | 20 | 阶段 1 | 是 |
| 竞态与锁边界 | `ChatServer` 编排 | 不跨模块持锁发送网络消息 | 21 | 阶段 1 | 是 |
| 用户领域模型 | `ChatStorage.h::User` | 身份、显示资料、状态 | 22 | 阶段 1 | 是 |
| 密码哈希 | `PasswordHasher.*` | PBKDF2、随机盐、恒时比较 | 23 | 阶段 1 | 是，先做离线实验 |
| 随机令牌与摘要 | `PasswordHasher`, `AuthService` | 会话凭据和数据库泄露防护 | 24 | 阶段 1 | 是 |
| 内部服务认证 | `ChatServer::registerFile`, `upload.js` | 用户令牌之外验证可信网关来源 | 24 | 阶段 1 | 是，先做伪造请求实验 |
| 用户会话管理 | `AuthService`, `ChatSession`, `UserManager` | 凭据、连接和在线状态分离 | 25 | 阶段 1 | 是 |
| 多设备状态 | `UserManager` | 一个用户多连接，首上线/末离线 | 26 | 阶段 1 | 是 |
| 权限检查 | `ChatServer::sendPrivate/sendFileMessage` | 好友关系决定可访问性 | 27 | 阶段 1 | 是 |
| SQLite | `ChatStorage.*` | 用户、会话、好友、消息、文件 | 28 | 阶段 1 | 是 |
| 预处理语句 | `ChatStorage.cc` | 参数绑定、防 SQL 注入 | 29 | 阶段 1 | 是 |
| 事务 | `migrate`, `respondToFriendRequest` | schema 和多表状态原子性 | 30 | 阶段 1 | 是 |
| WAL | `ChatStorage::init` | 持久化与读写协调 | 31 | 阶段 1 | 建议实验 |
| 数据库迁移 | `migrate`, `storage/migrations/` | 旧 messages 表增量升级并拒绝未来版本 | 32 | 阶段 1 | 是 |
| 在线备份 | `tools/backup_database.ps1` | 规范 `.backup`、WAL 诊断副本、清单校验 | 33 | 阶段 1 | 是 |
| HTTP multipart | `ws-gateway/upload.js` | 浏览器上传二进制 | 34 | 阶段 1 | 是 |
| Node Stream/背压 | `receiveUpload` | 暂停输入等待文件流 drain | 35 | 阶段 1 | 建议实验 |
| 原子重命名 | `upload.js` | 临时文件成功后发布 | 36 | 阶段 1 | 是 |
| WebSocket 网关 | `ws-gateway/server.js` | 浏览器与 TCP 服务桥接 | 37 | 既有/阶段 1 | 是 |
| Qt 信号/槽 | `qt-client/src/` | UI 到网络客户端状态变化 | 38 | 既有/阶段 1 | 是 |
| WebRTC 信令 | `CallManager`, `web-client/webrtc.js` | 建立一对一通话 | 39 | 既有回归 | 以后独立阶段 |
| 单元测试 | `tests/*.cc`, `upload.test.js` | 小模块确定性验证 | 40 | 阶段 1 | 是 |
| 端到端测试 | `e2e_protocol_test.js`, `e2e_http_upload_test.js` | 真实 socket、数据库与强制 HTTP 网关链路 | 41 | 阶段 1 | 是 |
| 回归测试 | `call_manager_test`, Qt build | 保证旧通话/客户端未破坏 | 42 | 阶段 1 | 是 |
| 压力测试 | `stress-test/`, `StressClient.cc` | 直接 TCP 协议负载；不代表网关容量 | 43 | 既有；阶段 1 仅烟雾 | 是 |
| 压测数据准备 | `VirtualUser::connect_and_login`, `establish_private_friendship` | 计时前创建测试账号与好友拓扑 | 43 | 阶段 1 | 是 |
| 性能指标 | `ServerMetrics.*`, `server_metrics_test.cc` | 连接、消息和延迟日志 | 44 | 既有，阶段 8 补回归 | 是 |
| 日志 | `main.cc`, Gateway log | 异步日志和连接事件 | 45 | 既有/阶段 1 | 是 |
| CMake/CI | `CMakeLists.txt`, `tests/CMakeLists.txt`, `.github/workflows/ci.yml` | C++17、Qt、SQLite、OpenSSL、Muduo、网关 | 46 | 阶段 1 / 阶段 8 | 是 |
| 部署 | `deploy/`, `deployment_readiness_test.js` | token 模板、目标门禁、备份/回滚顺序 | 47 | 阶段 1 / 阶段 9 | 是，先测试环境 |
| TLS | `tools/tls-proxy.js`, Qt `ChatClient` | 公网原生 TCP 加密与证书校验 | 48 | 阶段 2 | 是 |
| Origin 校验 | `origin-policy.js` | WebSocket 握手精确白名单 | 49 | 阶段 2 | 是 |
| 消息幂等/已读 | `ChatStorage`, `ChatServer` | 可靠消息生命周期 | 50 | 阶段 6 | 是 |
| 房间持久化 | `ChatStorage.*`, `rooms/room_members` | 重启恢复与成员权限 | 51 | 阶段 7 已实现 | 是 |
| 会话内搜索 | `ChatStorage::searchMessages` | 参数绑定、字面 LIKE、授权与游标分页 | 52 | 阶段 9 | 是 |

## 学习状态规则

- “代码出现”只说明 Codex 已实现或项目已有。
- “测试通过”只说明观察到的行为符合断言。
- 用户只有在能口头解释调用链、完成小修改、独立定位一次故障并写出最小实验后，
  才能把对应知识从“待验证”改为“初步掌握”。
- 能脱离现有代码重建最小版本，才算具备项目所有权的核心证据。
