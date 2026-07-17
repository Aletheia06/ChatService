# 阶段 3：会话与多设备管理

## 阶段边界

- 完成：活跃会话列表、撤销指定会话、撤销其他会话、验证旧密码后改密、WebSocket
  ping/pong 心跳和失效桥接清理、Web 端最小管理入口。
- 保持：PBKDF2 参数、30 天会话有效期、JSON-Line 协议、阶段 2 TLS/Origin 边界。
- 未做：设备指纹、登录限流、Argon2id、密码找回、拉黑、下载鉴权、消息状态、房间
  持久化、CI、搜索和部署。
- 云端目标仍为 `UNKNOWN / BLOCKED`；没有连接、探测、配置或部署服务器。

## 核心实现

1. `ChatStorage` 直接复用现有 `sessions.token_hash` 作为不透明 `session_id`，因此不新增
   schema 或迁移；数据库仍只保存令牌摘要，摘要不能代替原始 Bearer token。
2. `AuthService` 只返回当前账号未撤销且未过期的会话，字段为创建时间、最近活动时间、
   过期时间和当前标记；按 `user_id + session_id` 撤销，阻止跨账号管理。
3. 修改密码先验证旧密码；密码摘要更新与撤销其他会话位于同一 SQLite 事务中，失败时
   一并回滚，成功时当前会话保持有效。
4. `ChatServer` 串行化登录、恢复、退出和会话管理状态转换。已撤销的在线连接先收到
   `session_revoked`，随后从 `UserManager`、通话和房间在线状态中清理并关闭连接。
5. 网关定时发送 ping，超过 pong 超时后终止 WebSocket；浏览器异常关闭、后端 TCP
   先关闭和心跳超时都会释放桥接另一端。日志只记录连接编号、对端地址和原因。
6. Web 端新增折叠的 Account security 区域：刷新会话、撤销指定/其他会话、输入旧密码
   和新密码；没有增加设备指纹或阶段 4 权限功能。

## 数据流

```text
Web request -> ws-gateway -> ChatSession dispatch -> ChatServer auth-state lock
            -> AuthService policy -> ChatStorage transaction/query
            -> result + live revoked-session cleanup -> Web UI refresh/sign-out
```

## 最小验证集合

- 网关受影响模块：`npm run check` 与 `npm test`，7/7 通过；新增心跳测试覆盖正常 pong、
  无响应超时、浏览器异常退出和后端 TCP 先断开，既有 Origin/上传回归保持通过。
- 认证/存储：`chat_auth_storage_test_phase3` 退出 0；覆盖本人会话列表、跨账号拒绝、指定
  撤销、撤销其他会话、错误旧密码、事务失败回滚、成功改密、旧密码和其他令牌失效。
- 核心 E2E：`session_management_e2e_test.js` 对真实四线程 Muduo 服务端通过；覆盖两个设备、
  在线连接清理、当前会话自撤销和失效令牌拒绝。
- Web：`node --check web-client/app.js` 与 `node --check web-client/api/protocol.js` 通过。
- 代码卫生：`git diff --check` 通过；没有运行全量构建、全量回归、压力测试或部署验证。

## 独立审查

- 结论：`PASS WITH MINOR ISSUES`；无阻塞问题、无重要问题，不触发第二次审查。
- 确认：本人会话权限、摘要存储、改密事务、在线连接清理、四类心跳生命周期、Web
  最小入口、真实测试和阶段 4 边界均符合阶段范围。
- 技术债务：网关通用环境整数解析仍接受 `20ms` 这类部分数字；当前会话被撤销时，Web
  端明确提示可能随后被通用断线提示覆盖。两项均不影响安全结果或资源释放，不阻塞本阶段。

## 学习入口

先从 `tests/session_management_e2e_test.js` 看用户可见行为，再沿
`ChatSession::handleRequest -> ChatServer::changePassword -> AuthService::changePassword ->
ChatStorage::updatePasswordAndRevokeOtherSessions` 跟踪一次改密。重点观察：服务层负责规则，
存储层负责事务原子性，在线连接状态必须在数据库撤销后同步清理。
