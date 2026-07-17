# 阶段 8：可观测性、配置与持续集成

## 阶段边界

- 完成：整理 C++、TLS 入口、Qt 和网关配置边界；显式非法网关数字/心跳配置安全失败；
  为既有服务指标增加回归；建立 C++/CTest、Qt 和网关三条独立 CI 作业。
- 未做：新增监控/告警平台、生产秘密、浏览器自动化、压力测试、自动部署或任何远程
  操作。云目标仍为 `UNKNOWN / BLOCKED`。

## 核心实现

1. `.github/workflows/ci.yml` 在 push 和 pull request 上使用只读权限与作业超时：Ubuntu
   构建 C++ 并运行 CTest、构建 Qt GUI/TLS probe、用 Node 24 执行网关安装/语法/测试。
   工作流不包含 SSH、同步、部署和压测命令。
2. `ws-gateway/config.js` 对显式正整数做完整字符串、安全整数、端口/TTL 和 Node 定时器
   上限校验；心跳超时必须大于检查间隔。只有“未设置”才使用本地默认值。
3. `docs/CONFIGURATION.md` 记录编译期、运行时、本地默认和生产必填边界；历史部署模板
   不是已授权服务器事实。
4. `server_metrics_test.cc` 固定现有连接/丢弃/消息累计、区间消息速率、平均延迟和快照
   重置语义。本阶段没有引入新的监控或告警系统。

## 最小验证集合

- TDD 红灯：CI 文件不存在；非法网关数字配置被静默回退、心跳配置不检查相对关系。
- `node --test tests/ci_workflow_test.js`：1/1 通过；测试解析 YAML，并逐 job 校验权限、
  runner、超时、action 白名单、批准命令和部署/远程/压测禁令。
- `npm ci`、`npm run check` 与 `npm test`：锁文件安装和语法通过，12/12 测试通过。
- `chat_server_metrics_test_phase8`：退出 0。
- Qt：`cmake --build build-qt-client --config Release -j 2` 通过，GUI 与 TLS probe 均构建。
- 受影响 C++ 回归：`chat_protocol_test_phase6`、`chat_auth_storage_test_phase7` 和
  `chat_server_metrics_test_phase8` 均退出 0。
- 本机 WSL 原先没有 `cmake`/`ninja`；一次仅安装这两个工具的包管理操作在软件源阶段
  244 秒超时，未安装任何包且没有残留 `apt`/`dpkg` 进程。因此标准顶层 CMake/CTest
  不能在本机复跑，工作流也因禁止自动推送而尚未在 GitHub 执行；这些限制不伪装成通过。

## 独立审查

独立审查结论为 `PASS WITH MINOR ISSUES`，没有阻塞项，因此按规则不启动第二次审查。
审查发现 Node 会把超过 `2147483647ms` 的定时器压成 1ms，而原配置只限制到安全整数；
同时原 CI 守卫只是全文正则，不能证明命令属于正确 job，也未覆盖发布 action/云工具。
修复后心跳与 HTTP 后端定时器拒绝溢出值并有红绿测试；CI 守卫使用锁定的 `yaml` 开发
依赖解析结构，对三个 job、批准 action/命令和禁用范围逐项检查。C++ job 也显式安装
`build-essential`。`npm ci` 后的网关 12/12 和 CI 守卫 1/1 已重新通过。

## 学习入口

先看 `tests/ci_workflow_test.js`，解释“测试 CI 本身”能防止哪些范围漂移；再看
`ws-gateway/runtime-config.test.js`，比较“没设置所以用默认值”和“写错了却被静默忽略”
的风险；最后看三个 CI job，说明为什么构建、常规测试、部署和压测必须是不同边界。
