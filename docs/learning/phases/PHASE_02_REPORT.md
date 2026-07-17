# 阶段 02 报告：传输安全

## 阶段边界

- 完成：本地/测试 TLS 入口、Qt 证书链与主机名校验、WebSocket 精确 Origin 白名单。
- 保持：JSON-Line 消息名称和字段、回环 `127.0.0.1:8888` Muduo 监听器、浏览器桥接逻辑。
- CLI：继续作为固定回环地址的明文测试客户端，不具备公网连接配置。
- 未做：会话管理、心跳、拉黑、下载鉴权、消息状态、房间持久化、CI、搜索和部署。
- 云端：目标仍为 `UNKNOWN / BLOCKED`，没有连接、探测或部署。
- 数据库：没有 schema 或数据变化，不需要迁移或备份。

## 核心实现

### TLS 入口与 Qt

`tools/tls-proxy.js` 使用 Node TLS 终止加密，再把解密后的字节流转发到字面量回环地址。
证书链和私钥只从 `TLS_CERT_FILE`、`TLS_KEY_FILE` 指向的仓库外文件读取；后端若不是
`127.0.0.1` 或 `::1`，配置直接失败。

Qt `ChatClient` 从 `QTcpSocket` 改为 `QSslSocket`：

1. 输入 TLS 主机、端口和可选测试 CA 路径。
2. 设置 `VerifyPeer` 和待校验主机名。
3. 只有 `encrypted` 信号触发后才向 UI 报告已连接并发送登录。
4. 任一 `sslErrors` 都报告错误并中止 socket；没有 `ignoreSslErrors` 或明文重试。
5. 本地测试 CA 通过 `CHATSERVICE_CA_CERT` 加入；正式可信证书使用系统信任库。

默认 Qt 目标改为安全的本地测试入口 `localhost:9443`，不再包含旧服务器地址。

### WebSocket Origin

`WS_ALLOWED_ORIGINS` 是逗号分隔的精确 HTTP(S) Origin 列表。配置解析拒绝通配符、路径、
空项和非 Origin 值。HTTP upgrade 在创建 WebSocket 前检查精确字符串；缺失、不可信及
相似前后缀均返回 403。拒绝日志只记录对端地址和 Origin 是否存在，不记录原始头、令牌
或密码。生产 PM2 模板缺少有效 Origin 时安全失败。

## 文件职责

- `tools/tls-proxy.js`：TLS 终止和回环 TCP 转发。
- `qt-client/src/ChatClient.*`：Qt TLS 握手、信任链、主机名和失败处理。
- `qt-client/tests/TlsProbe.cpp`：无界面的真实 Qt TLS 登录探针。
- `ws-gateway/origin-policy.js`：Origin 配置解析与精确匹配。
- `ws-gateway/server.js`：在 upgrade 边界应用策略；工厂接口只为真实监听测试提供隔离实例。
- `tests/tls_proxy_test.js`、`ws-gateway/origin-policy.test.js`：成功/失败传输路径。

## 测试证据

实际在 Windows 11、Node `v24.15.0`、Qt 6.11.1 MinGW Release 环境执行：

1. `npm run check`：通过。
2. `npm test`：6/6 通过；包含显式环境 Origin、精确允许、不可信/相似来源/缺失来源拒绝，
   以及既有上传回归。
3. `cmake --build build-qt-client --config Release`：GUI 和 TLS probe 均构建通过。
4. 设置 `CHAT_QT_TLS_PROBE` 后执行 `node --test tests/tls_proxy_test.js`：5 项通过，
   真实服务项因需要外部服务按预期跳过。
   - 受信 CA + `localhost`：TLS 后发送 `login` 并收到 `login_result`。
   - 未提供正确 CA：失败。
   - 使用错误主机名：失败。
   - Qt 直连明文后端：失败，没有降级。
   - TLS 入口使用非回环明文后端：配置失败。
5. 临时启动真实 `build-wsl/phase1-final/chat_server_phase1` 和隔离 SQLite 测试库，设置
   `CHAT_TEST_REAL_SERVER=1` 只运行真实服务项：1/1 通过。加密客户端依次完成注册、错误
   密码拒绝、正确密码登录，并验证 64 位 token、过期时间和多设备策略字段。这条链路为：

   `Node TLS 客户端 → TLS proxy → Muduo → ChatSession → AuthService → SQLite`。

6. `git diff --check`：通过。

测试替身仅用于快速验证 TLS 转发和 Qt 信号时序；阶段必需的核心冒烟使用了真实
ChatService 服务端。阶段 1 服务端代码和协议没有变化，因此本阶段未重复全量 TCP E2E。

## 已知限制与技术债务

- `tools/tls-proxy.js` 是本地/测试入口，不负责自动申请、轮换证书、零停机切换或 mTLS。
- 浏览器页面必须从显式允许的 HTTP(S) Origin 提供；`file://` 的 opaque Origin 被拒绝。
- CLI 保持回环明文测试用途；若未来增加可配置远程地址，必须先实现 TLS 客户端。
- 全量 CMake/CTest、全量阶段 1 E2E、压力测试和真实部署验证留到阶段 9。

## 独立审查

- 固定起点：`4aae2083e440ad4db0386fb6da0cf9c856304ab9`。
- 第一次审查：`FAIL`。
  - 阻塞：核心登录冒烟只经过测试替身，没有真实 Muduo/AuthService/SQLite。
  - 重要：TLS 握手后的 client socket 缺少 `error` 监听，异常可能终止代理进程。
  - 一般：端口解析接受部分数字；Origin 测试的意外 `error` 路径可能挂起。
- 修复：增加可显式启用的真实服务端 TLS 注册/登录测试；处理已握手 client `error` 并
  释放后端；端口改为完整十进制校验；Origin 测试遇到意外错误立即失败。
- 修复验证：网关 6/6、常规 TLS/Qt 5 项、真实服务端 TLS 1/1 和 `git diff --check` 通过。
- 第二次复查：因第一次存在阻塞项，按策略允许一次；结论 `PASS`，无阻塞、重要或一般
  问题，确认首审三项均已修复且没有阶段 3 范围蔓延。

## 五分钟阅读入口

先看 `ws-gateway/origin-policy.test.js` 的允许/拒绝表，再看 `server.js` 的 `upgrade` 回调；
随后从 `qt-client/tests/TlsProbe.cpp` 追到 `ChatClient::connectToServer`、`onEncrypted` 和
`onSslErrors`。重点解释：为什么 TCP connected 还不能代表 TLS 可安全发送密码。

## 从零重建练习

写一个最小 Node TLS echo 入口：证书从参数读取，解密后只转发到 `127.0.0.1`；再写三条
测试证明受信 CA 成功、错误主机名失败、明文客户端失败。最后用自己的话说明证书链校验
和主机名校验分别防止什么攻击。
