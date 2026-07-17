# muduo 完全读懂学习路线

目标：以 muduo 为主线，系统掌握 C++、Linux、TCP/IP、I/O 多路复用、Reactor 模式、并发编程、调试测试和性能分析。这个文件不是“泛泛地学 C++、学 TCP”，而是一份可以逐项执行、逐项打勾的路线图。

适用对象：C++ 基础很少、TCP 几乎从零开始，但愿意长期投入，最终希望能完整理解 muduo 并能独立写出一个小型 C++ 网络库。

重要现实：muduo 是 Linux 网络库。在 Windows 上建议使用 WSL2 Ubuntu 学习和构建。Windows 文件路径可以通过 WSL 的 `/mnt/d/desk/programming/MyProjects/muduo` 访问，但编译、运行、`gdb`、`strace`、`tcpdump` 等实验应在 Linux 环境里做。

## 0. 使用方法

每一项任务都按这个固定节奏执行：

1. 概念预习：用 ChatGPT 问“这个概念是什么、为什么 muduo 需要它、给一个最小例子”。
2. 本地定位：用 Codex 在本地源码中找真实使用点。
3. 最小实验：自己写一个 20 到 80 行的小程序或修改一个 muduo example。
4. 编译运行：用 `g++`、`cmake`、`make`、`ctest` 验证。
5. 观察证据：用 `gdb`、`strace`、`ss`、`tcpdump`、日志或单元测试证明自己理解了。
6. 输出笔记：在自己的 `notes/` 目录下写一页短笔记，包含“概念、代码位置、实验、现象、我踩的坑”。

建议你在 muduo 根目录下创建自己的学习目录：

```bash
mkdir -p notes labs/cpp labs/linux labs/net labs/muduo
```

建议每个任务结束时留下一个小产物：

- 一段可编译代码
- 一条能复现的命令
- 一张调用链图
- 一份 10 到 30 行笔记
- 一个你亲自加过日志的运行结果

## 1. 工具分工

工具缩写如下，后面的任务表会直接使用这些缩写。

| 工具 | 用途 |
|---|---|
| ChatGPT | 讲概念、打比方、拆难点、检查你的理解是否偏了 |
| Codex | 读本地源码、搜索调用链、改 example、写实验代码、跑命令 |
| rg | 搜索符号、类名、函数名、宏、注释 |
| g++/clang++ | 编译最小 C++ 实验 |
| CMake/make | 构建 muduo 和 examples |
| gdb | 断点、单步、查看调用栈、查看对象状态 |
| strace | 观察系统调用，尤其是 socket、epoll、read、write |
| ss/lsof | 查看端口、连接状态、进程 fd |
| tcpdump/Wireshark | 抓 TCP 包，看三次握手、四次挥手和数据包 |
| perf | 性能采样，看热点函数 |
| valgrind/ASan/TSan | 查内存错误和线程问题 |
| man | 查 Linux 系统调用和库函数 |
| cppreference | 查 C++ 语法、标准库和对象生命周期细节 |
| Godbolt | 看 C++ 小例子的编译结果和汇编，可选 |

## 2. 总体路线

不要一上来读 `EventLoop.cc`。正确顺序是先建立小闭环，再逐层深入。

| 阶段 | 名称 | 阶段目标 | 主要源码入口 | 最小验收 |
|---|---|---|---|---|
| 0 | 环境和工作流 | 能在 Linux/WSL 下构建、运行、搜索、调试 | `README`、`build.sh`、`CMakeLists.txt` | 跑通一个 example |
| 1 | 从 echo 进入 | 看懂一个最小服务器如何写出来 | `examples/simple/echo` | 能改 echo 行为 |
| 2 | C++ 核心语法 | 补齐读 muduo 所需的经典 C++ 和 C++11 | `muduo/base`、`muduo/net/*.h` | 看懂头文件里的类型和回调 |
| 3 | Linux 编程地基 | 理解 fd、进程、线程、系统调用、文件和时间 | `muduo/base` | 能用 strace 解释程序行为 |
| 4 | TCP 和 socket | 理解 TCP 连接、收发、关闭、非阻塞 | `Socket`、`SocketsOps`、`Acceptor` | 能写阻塞和非阻塞 echo |
| 5 | I/O 多路复用 | 掌握 poll/epoll 和事件驱动 | `Poller`、`EPollPoller`、`Channel` | 能写一个极简 epoll echo |
| 6 | Reactor 模式 | 理解 EventLoop、Channel、Poller 如何协作 | `EventLoop`、`Channel` | 能画出一次消息到达调用链 |
| 7 | muduo/base | 看懂日志、线程、锁、队列、时间工具 | `muduo/base` | 能解释 AsyncLogging |
| 8 | muduo/net 核心 | 完整读懂连接建立、读写、关闭、定时器 | `TcpServer`、`TcpConnection` | 能解释连接生命周期 |
| 9 | 多线程模型 | 理解 one loop per thread 和线程池 | `EventLoopThreadPool` | 能解释连接如何分配到 I/O 线程 |
| 10 | 协议和 examples | 学会基于 muduo 写协议和服务 | `examples/*` | 写一个 length-header 协议服务 |
| 11 | 调试测试性能 | 会验证、定位 bug、看性能热点 | `tests`、`examples` | 能写测试并用 gdb/strace/perf 解释 |
| 12 | 自己重写小 muduo | 用自己的代码复刻核心骨架 | `labs/muduo` | 写出 mini reactor + tcp server |
| 13 | 现代 C++ 扩展 | 全面补齐不在 muduo 中但工程常用的现代 C++ | 自建 labs | 能把旧写法改成现代写法并说清权衡 |

## 3. 阶段任务详解

### 阶段 0：环境和工作流

目标：先让代码真的跑起来。不要只看书，不跑程序很容易产生“我懂了”的错觉。

必做任务：

| 编号 | 任务 | 具体执行 | 工具 | 产物 |
|---|---|---|---|---|
| S0-01 | 建立 Linux 环境 | 在 WSL2 Ubuntu 或 Linux 虚拟机安装 `g++ cmake make libboost-dev gdb strace tcpdump netcat-openbsd` | Codex, shell | `notes/S0-01-env.md` |
| S0-02 | 确认源码位置 | 在 Linux 里进入 `/mnt/d/desk/programming/MyProjects/muduo`，运行 `pwd`、`ls` | shell | 记录源码路径 |
| S0-03 | 搜索入口文件 | 运行 `rg "class EventLoop|class TcpServer|setMessageCallback"` | rg, Codex | 一份符号位置表 |
| S0-04 | 阅读构建脚本 | 逐行解释 `build.sh` 和顶层 `CMakeLists.txt` | Codex, ChatGPT | 构建流程图 |
| S0-05 | 构建项目 | 运行 `./build.sh`，若失败就记录缺什么库 | CMake, make, Codex | 构建日志 |
| S0-06 | 跑 echo | 运行 echo server，用 `nc 127.0.0.1 <port>` 发消息 | shell, nc | 一次收发截图或日志 |
| S0-07 | 打断点 | 对 echo 的 `onMessage` 打断点并查看调用栈 | gdb, Codex | `bt` 调用栈笔记 |
| S0-08 | 系统调用观察 | 用 `strace -f -e trace=network,read,write,poll,epoll_wait` 观察 echo | strace | 系统调用摘要 |

### 阶段 1：从 echo 进入 muduo

目标：从最小业务代码开始读，不先陷进内部细节。

必做任务：

| 编号 | 任务 | 具体执行 | 工具 | 产物 |
|---|---|---|---|---|
| S1-01 | 读 `main.cc` | 找到 `EventLoop`、`InetAddress`、`EchoServer`、`loop.loop()` 的创建顺序 | Codex, rg | 对象创建顺序图 |
| S1-02 | 读 `echo.h` | 说明 `EchoServer` 为什么持有 `TcpServer server_` | Codex, ChatGPT | 类关系图 |
| S1-03 | 读 `echo.cc` | 解释 `std::bind`、`_1`、`_2`、`_3` 对应哪些回调参数 | ChatGPT, Codex | 回调参数表 |
| S1-04 | 改欢迎消息 | 连接建立时主动 `send("hello\n")` | Codex, make, nc | 可运行改动 |
| S1-05 | 改大写回显 | 在 `onMessage` 中把收到内容转大写再发回 | Codex, g++ | `labs/muduo/echo_upper.md` |
| S1-06 | 加连接计数 | 维护当前连接数，每次连接/断开打印 | Codex | 连接数日志 |
| S1-07 | 加定时输出 | 每 5 秒打印当前连接数 | Codex, ChatGPT | 定时器调用点笔记 |
| S1-08 | 画消息路径 | 从 `nc` 发一个字节到 `onMessage`，画调用路径 | gdb, Codex | 调用链图 |

### 阶段 2：C++ 基础到 muduo 可读水平

目标：不是孤立学语法，而是每个语法都要在 muduo 里找到对应使用点。

学习方法：每个 C++ 概念都做三件事：写一个最小例子，在 muduo 搜索用法，写一句“这里为什么这么用”。

### 阶段 3：Linux、TCP、epoll 和 Reactor

目标：把 muduo 背后的操作系统行为看见。你应该能用 `strace` 证明 `EventLoop` 最终在等 `epoll_wait`，能用 `tcpdump` 看见 TCP 的连接和关闭。

### 阶段 4：完整读源码

推荐阅读顺序：

1. `examples/simple/echo/main.cc`
2. `examples/simple/echo/echo.h`
3. `examples/simple/echo/echo.cc`
4. `muduo/net/TcpServer.h`
5. `muduo/net/TcpServer.cc`
6. `muduo/net/Acceptor.h`
7. `muduo/net/Acceptor.cc`
8. `muduo/net/EventLoop.h`
9. `muduo/net/EventLoop.cc`
10. `muduo/net/Channel.h`
11. `muduo/net/Channel.cc`
12. `muduo/net/Poller.h`
13. `muduo/net/poller/EPollPoller.h`
14. `muduo/net/poller/EPollPoller.cc`
15. `muduo/net/TcpConnection.h`
16. `muduo/net/TcpConnection.cc`
17. `muduo/net/Buffer.h`
18. `muduo/net/Buffer.cc`
19. `muduo/net/TimerQueue.h`
20. `muduo/net/TimerQueue.cc`
21. `muduo/net/EventLoopThread.h`
22. `muduo/net/EventLoopThread.cc`
23. `muduo/net/EventLoopThreadPool.h`
24. `muduo/net/EventLoopThreadPool.cc`

## 4. 细粒度学习清单

下面的清单是这份路线的核心。每一项都尽量拆到“一个专门概念 + 一个具体动作 + 一个工具 + 一个可检查产物”。

### A. 环境、构建、工具链

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| A001 | WSL2 与 Linux 用户态 | 在 WSL 中进入 muduo 目录，确认 `uname -a` 和 `g++ --version` | shell | `notes/A001.md` |
| A002 | 包管理器 | 安装构建依赖并记录每个包的用途 | apt, ChatGPT | 依赖说明表 |
| A003 | 编译器版本 | 比较 `g++ --version` 与 `clang++ --version` 输出 | shell | 版本记录 |
| A004 | CMake 配置阶段 | 解释 `cmake` 生成 Makefile 的过程 | ChatGPT, Codex | 构建流程图 |
| A005 | Make 构建阶段 | 运行 `make VERBOSE=1` 看真实编译命令 | make | 一条完整编译命令注释 |
| A006 | 编译选项 `-Wall` | 故意写一个未使用变量，观察 warning | g++ | warning 笔记 |
| A007 | 编译选项 `-Werror` | 解释 warning 变 error 的工程意义 | ChatGPT | 50 字总结 |
| A008 | 编译选项 `-std=c++11` | 写一个 lambda，分别用 C++03 和 C++11 编译 | g++ | 编译差异记录 |
| A009 | Debug/Release | 分别构建 Debug 和 Release，看 `-O0`、`-O2` | CMake, make | 两条编译命令 |
| A010 | `compile_commands.json` | 找到文件并解释 clangd 为什么需要它 | Codex | 路径和用途说明 |
| A011 | 静态库与可执行文件 | 找出 muduo 生成的库和 example 可执行文件 | shell | 文件列表 |
| A012 | include 路径 | 解释 `#include "muduo/net/TcpServer.h"` 如何被找到 | g++, Codex | include 搜索图 |
| A013 | 链接阶段 | 故意少链接一个库，观察 undefined reference | g++ | 链接错误笔记 |
| A014 | 符号查看 | 用 `nm -C` 查看 `TcpServer` 符号 | nm | 符号片段 |
| A015 | 动态依赖 | 用 `ldd` 查看 example 依赖哪些动态库 | ldd | 依赖表 |
| A016 | 代码搜索 | 用 `rg "TcpConnectionPtr"` 找全部位置 | rg | 搜索结果摘要 |
| A017 | 文件树阅读 | 用 `tree` 或 `find` 画 muduo 顶层结构 | shell | 目录树 |
| A018 | 单元测试入口 | 找到 `muduo/base/tests` 和 `muduo/net/tests` | rg, Codex | 测试清单 |
| A019 | 运行测试 | 执行 `ctest` 或直接运行某个 unittest | CTest | 测试结果 |
| A020 | 最小复现实验 | 建立 `labs/cpp/hello.cc` 并用手写命令编译 | g++ | 可执行文件 |

### B. C++ 经典语法和对象模型

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| B001 | 翻译单元 | 写 `a.cc`、`b.cc`、`main.cc`，理解分别编译 | g++ | 三文件编译命令 |
| B002 | 头文件保护 | 对比 `#ifndef` include guard 和重复 include | g++ | 实验代码 |
| B003 | 声明与定义 | 故意在头文件定义普通全局变量，制造 multiple definition | g++ | 错误笔记 |
| B004 | 命名空间 | 解释 `muduo::net::TcpServer` 的命名空间层级 | Codex | 层级图 |
| B005 | 类定义 | 写一个 `Counter` 类，含私有成员和公开方法 | g++ | `labs/cpp/class_counter.cc` |
| B006 | 对象布局 | 用 `sizeof` 观察空类、含 int 类、虚函数类大小 | g++ | sizeof 表 |
| B007 | 构造函数 | 写普通构造和默认构造，观察初始化时机 | g++ | 输出日志 |
| B008 | 成员初始化列表 | 对比初始化列表和构造体内赋值 | ChatGPT, g++ | 差异笔记 |
| B009 | 析构函数 | 写一个类在析构时打印，观察作用域结束 | g++ | 析构顺序日志 |
| B010 | RAII | 用类封装 `FILE*` 或 fd，析构自动关闭 | g++, man | RAII 小程序 |
| B011 | 拷贝构造 | 写 `BufferLike` 类打印拷贝构造 | g++ | 拷贝日志 |
| B012 | 拷贝赋值 | 区分 `T b=a` 和 `b=a` | g++ | 实验笔记 |
| B013 | 禁止拷贝 | 阅读 `muduo/base/noncopyable.h` 并写自己的版本 | Codex, g++ | `NonCopyable` 实验 |
| B014 | `const` 成员函数 | 找 `TcpServer::name() const`，解释 const 位置 | Codex | const 笔记 |
| B015 | `const` 对象 | 写一个 const 对象，只能调 const 方法 | g++ | 编译实验 |
| B016 | 引用 | 写传值、传引用、传 const 引用三个函数比较拷贝 | g++ | 输出和解释 |
| B017 | 指针 | 写指针传参修改外部变量 | g++ | 最小代码 |
| B018 | 空指针 | 对比 `NULL`、`0`、`nullptr` | ChatGPT, g++ | 差异笔记 |
| B019 | this 指针 | 在成员函数中打印 `this` 地址 | g++ | 地址输出 |
| B020 | 静态成员 | 写静态计数器，理解所有对象共享 | g++ | 静态成员实验 |
| B021 | static 局部变量 | 写函数内 static 计数器 | g++ | 输出记录 |
| B022 | 枚举 | 读 `TcpServer::Option` 并写 `enum class` 对比 | Codex, g++ | enum 对比笔记 |
| B023 | 访问控制 | 故意访问 private 成员，观察错误 | g++ | 编译错误 |
| B024 | 组合 | 解释 `EchoServer` 组合 `TcpServer` 的设计 | Codex | 类关系图 |
| B025 | 继承 | 找 `TcpConnection : noncopyable, enable_shared_from_this` | rg, Codex | 继承列表说明 |
| B026 | public/private 继承 | 写三个继承小例子观察访问权限 | g++ | 权限表 |
| B027 | 虚函数 | 写基类指针调用派生类方法 | g++ | 虚调用实验 |
| B028 | 虚析构 | 写无虚析构导致派生析构不调用的例子 | g++ | 问题复现 |
| B029 | override | 写错函数签名，用 `override` 捕获错误 | g++ | 编译错误 |
| B030 | 函数重载 | 写 `send(int)`、`send(string)` 观察重载解析 | g++ | 重载笔记 |
| B031 | 默认参数 | 找 muduo 中默认参数并解释调用点 | rg | 默认参数列表 |
| B032 | 初始化顺序 | 写成员声明顺序和初始化列表顺序不一致的类 | g++ | warning 记录 |
| B033 | 前向声明 | 找 `class EventLoop;`，解释减少头文件依赖 | rg, Codex | 前向声明笔记 |
| B034 | 不完整类型 | 用 `unique_ptr<Incomplete>` 复现析构位置要求 | g++ | 实验代码 |
| B035 | inline 函数 | 找头文件中的短函数，解释为何放头文件 | rg | inline 使用点 |
| B036 | 宏 | 阅读 `CHECK_PTHREAD_RETURN_VALUE` 的相关用法 | rg, Codex | 宏展开说明 |
| B037 | 条件编译 | 找 `#ifdef`，解释平台或调试分支 | rg | 条件编译表 |
| B038 | 类型别名 typedef | 找 `TcpConnectionPtr`，解释 `typedef shared_ptr` | rg, Codex | 类型别名表 |
| B039 | using 别名 | 把一个 typedef 实验改成 `using` | g++ | 对比代码 |
| B040 | 作用域解析 | 解释 `muduo::net::sockets::createNonblockingOrDie` | Codex | 名字查找笔记 |
| B041 | 运算符重载 | 写 `Timestamp` 风格的比较运算符实验 | g++ | 操作符实验 |
| B042 | 流输出 | 阅读 `LogStream`，写一个 `operator<<` 实验 | Codex, g++ | 流式日志小例子 |
| B043 | 异常基础 | 阅读 `Exception.h`，写 throw/catch 实验 | Codex, g++ | 异常栈笔记 |
| B044 | noexcept | 写析构函数中抛异常的危险实验，不在生产运行 | ChatGPT, g++ | noexcept 说明 |
| B045 | C API 与 C++ 封装 | 对比 `Socket` 类和原始 socket fd | Codex | 封装边界图 |

### C. C++ 现代特性和标准库

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| C001 | `auto` | 在实验中用显式类型和 auto 各写一遍 | g++ | 类型推导笔记 |
| C002 | `decltype` | 对变量和表达式使用 `decltype`，打印 typeid 名称 | g++ | 最小代码 |
| C003 | 范围 for | 遍历 vector，改写传统 for | g++ | 对比代码 |
| C004 | lambda 基础 | 写无捕获、有捕获、mutable lambda | g++ | lambda 表 |
| C005 | lambda 捕获值 | 写 `[x]` 捕获后修改外部 x，观察结果 | g++ | 输出笔记 |
| C006 | lambda 捕获引用 | 写 `[&x]` 修改外部 x | g++ | 输出笔记 |
| C007 | lambda 生命周期风险 | 返回引用捕获 lambda，说明悬垂引用 | ChatGPT, ASan | 风险笔记 |
| C008 | `std::function` | 写函数指针、lambda、成员函数统一放入 function | g++ | `function.cc` |
| C009 | 类型擦除 | 解释 `std::function` 为什么可以装不同可调用对象 | ChatGPT | 100 字说明 |
| C010 | `std::bind` | 复刻 `EchoServer::onMessage` 的 bind 调用 | g++ | bind 实验 |
| C011 | placeholders | 解释 `_1`、`_2`、`_3` 和回调实参位置 | Codex, g++ | 参数映射表 |
| C012 | 成员函数指针 | 写 `&Class::method` 最小例子 | g++ | 编译代码 |
| C013 | `std::move` | 写 string move 后观察源对象状态 | g++ | move 笔记 |
| C014 | 左值/右值 | 写重载 `f(const T&)` 和 `f(T&&)` | g++ | 调用结果 |
| C015 | 右值引用 | 写移动构造函数日志 | g++ | 移动构造实验 |
| C016 | 完美转发 | 写 `template<class F> wrapper(F&&)` 调用 | g++ | 转发笔记 |
| C017 | `unique_ptr` | 封装一个不可拷贝资源 | g++ | unique_ptr 实验 |
| C018 | `shared_ptr` | 创建连接对象风格的 shared ownership 实验 | g++ | 引用计数日志 |
| C019 | `weak_ptr` | 写 weak_ptr 观察对象是否还活着 | g++ | weak_ptr 实验 |
| C020 | `enable_shared_from_this` | 复刻 `TcpConnection` 自持有回调场景 | g++ | 生命周期图 |
| C021 | 循环引用 | 写 A 持有 B、B 持有 A 的 shared_ptr 泄漏例子 | ASan/valgrind | 泄漏说明 |
| C022 | `make_shared` | 对比 `new` 和 `make_shared` | g++ | 写法对比 |
| C023 | `make_unique` | 写 C++14 make_unique 实验，说明 muduo 用 C++11 的限制 | g++ | 兼容性笔记 |
| C024 | `std::atomic` | 写多线程计数器，比较普通 int 和 atomic | g++ | 竞态实验 |
| C025 | 内存序初步 | 只掌握 `memory_order_relaxed` 和默认 seq_cst 的区别 | ChatGPT | 简短笔记 |
| C026 | `std::thread` | 写两个线程打印 tid | g++ | 线程实验 |
| C027 | `std::mutex` | 用 mutex 保护 vector | g++ | 锁实验 |
| C028 | `std::lock_guard` | 对比手动 lock/unlock 和 RAII 锁 | g++ | 异常安全说明 |
| C029 | `std::condition_variable` | 写生产者消费者队列 | g++ | 阻塞队列实验 |
| C030 | `std::chrono` | 写毫秒、秒、时间点转换 | g++ | chrono 笔记 |
| C031 | `std::array` | 对比 C 数组和 array | g++ | 边界访问实验 |
| C032 | `std::vector` | 写 append/read/retrieve 风格的 buffer 实验 | g++ | vector buffer |
| C033 | `std::deque` | 写队列实验，理解两端操作 | g++ | deque 笔记 |
| C034 | `std::map` | 找 `TcpServer::ConnectionMap`，写插入删除实验 | Codex, g++ | map 实验 |
| C035 | `std::unordered_map` | 对比 map 有序和 unordered_map 哈希 | g++ | 查找实验 |
| C036 | 迭代器失效 | vector erase 后使用旧迭代器，用 ASan 查 | ASan | 失效笔记 |
| C037 | string 与 string_view | 对比 muduo `StringPiece` 和现代 `string_view` | Codex, ChatGPT | 对比笔记 |
| C038 | `boost::any` | 找 `EventLoop::context_`，写 any 存取实验 | Codex, g++ | any 实验 |
| C039 | `std::any` | 用 C++17 改写 any 实验 | g++ | boost/std 对比 |
| C040 | `std::optional` | 写可选返回值，说明比哨兵值清楚 | g++ | optional 实验 |
| C041 | `std::variant` | 写状态机事件 variant | g++ | variant 实验 |
| C042 | `constexpr` | 写编译期函数，和普通函数对比 | g++ | constexpr 笔记 |
| C043 | `static_assert` | 写类型大小断言 | g++ | 断言实验 |
| C044 | 模板函数 | 写 `maxValue<T>` 并看实例化错误 | g++ | 模板错误笔记 |
| C045 | 模板类 | 写 `BlockingQueue<T>` 的极简版 | g++ | 小队列 |
| C046 | 类型萃取 | 用 `std::is_same`、`std::is_integral` | g++ | traits 实验 |
| C047 | SFINAE 初步 | 写 enable_if 限制整数函数 | g++ | SFINAE 笔记 |
| C048 | concepts | 写 C++20 concept 版本，理解现代约束 | g++ | concept 实验 |
| C049 | 聚合初始化 | 写 struct 初始化，比较 C++11/20 差异 | g++ | 初始化笔记 |
| C050 | uniform initialization | 对比 `()`、`{}` 的窄化转换 | g++ | 初始化差异 |
| C051 | explicit | 写单参数构造导致隐式转换，再加 explicit | g++ | 错误示例 |
| C052 | delete/default | 写 `=delete` 禁止拷贝，`=default` 默认析构 | g++ | 现代 noncopyable |
| C053 | override/final | 写 final 类和 final 方法 | g++ | 继承实验 |
| C054 | 属性 `[[nodiscard]]` | 给返回错误码函数加属性，观察 warning | g++ | 属性笔记 |
| C055 | 属性 `[[maybe_unused]]` | 消除未使用变量 warning | g++ | 属性实验 |
| C056 | 属性 `[[deprecated]]` | 标记旧函数，观察调用 warning | g++ | warning 记录 |
| C057 | 属性 `[[fallthrough]]` | 写 switch fallthrough 并标注 | g++ | switch 实验 |
| C058 | 属性 `[[likely]]` | 写分支提示，知道它只是优化提示 | ChatGPT, g++ | 说明笔记 |
| C059 | 三/五/零法则 | 给资源类分别实现拷贝、移动、析构 | g++ | rule of five 实验 |
| C060 | ABI 基础 | 改类成员顺序，观察 `sizeof` 和符号不变/变化 | nm, g++ | ABI 笔记 |
| C061 | `extern "C"` | 写 C++ 调 C 函数导出名差异 | nm, g++ | 符号对比 |
| C062 | 名字改编 | 用 `nm -C` 观察 C++ 函数名 | nm | demangle 笔记 |
| C063 | 异常安全 | 写函数中途 throw，RAII 资源仍释放 | g++ | 异常安全实验 |
| C064 | 头文件依赖控制 | 给一个头文件减少 include 改成前向声明 | Codex | include 优化笔记 |
| C065 | PIMPL 初步 | 写一个隐藏实现细节的小类 | g++ | pimpl 实验 |
| C066 | `span` | 用 C++20 `std::span` 表示连续内存视图 | g++ | span 实验 |
| C067 | ranges | 用 ranges filter 一个 vector | g++ | ranges 小例子 |
| C068 | coroutine 概念 | 写或阅读最小 coroutine，只理解它和 muduo 回调的关系 | ChatGPT | 概念对比 |
| C069 | modules 概念 | 了解 modules 解决的头文件问题，不要求用于 muduo | ChatGPT | 200 字笔记 |
| C070 | C++ 标准演进 | 建一张 C++98/03/11/14/17/20/23 特性表 | ChatGPT, cppreference | 特性地图 |

### D. Linux 基础和系统编程

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| D001 | shell 当前目录 | 用 `pwd`、`cd`、相对路径和绝对路径操作 muduo | shell | 路径笔记 |
| D002 | 文件权限 | 用 `ls -l` 解释可执行位 | shell | 权限说明 |
| D003 | 进程 | 运行 echo server，用 `ps -ef` 找进程 | ps | PID 记录 |
| D004 | 父子进程 | 写 `fork()` 实验打印 pid/ppid | g++, man | fork 实验 |
| D005 | exec | 写 fork 后 exec `/bin/echo` | g++ | exec 实验 |
| D006 | 退出状态 | 用 `waitpid` 获取子进程退出码 | g++ | wait 实验 |
| D007 | 文件描述符 | 打开文件，打印 fd 数字 | g++, man | fd 实验 |
| D008 | 标准输入输出错误 | 理解 fd 0/1/2，重定向输出到文件 | shell | 重定向笔记 |
| D009 | open/read/write/close | 不用 iostream，用系统调用复制文件 | g++ | copyfile 程序 |
| D010 | errno | 故意打开不存在文件，打印 errno 和 strerror | g++ | 错误处理笔记 |
| D011 | 阻塞 read | 对 pipe 调用 read，观察没有数据时阻塞 | g++ | 阻塞实验 |
| D012 | 非阻塞 fd | 用 `fcntl` 设置 O_NONBLOCK，观察 EAGAIN | g++ | 非阻塞实验 |
| D013 | pipe | 写父子进程 pipe 通信 | g++ | pipe 实验 |
| D014 | socketpair | 用 socketpair 做本地双向通信 | g++ | socketpair 实验 |
| D015 | dup/dup2 | 把 stdout 重定向到文件 | g++ | dup2 实验 |
| D016 | lsof | 查看 echo server 打开的 fd | lsof | fd 列表 |
| D017 | `/proc/<pid>/fd` | 进入 proc 查看 fd 符号链接 | shell | proc 截图/记录 |
| D018 | 信号 | 写 SIGINT handler，理解 Ctrl-C | g++ | signal 实验 |
| D019 | SIGPIPE | 对关闭的 socket 写数据，观察 SIGPIPE/EPIPE | g++, strace | SIGPIPE 笔记 |
| D020 | 线程 | 用 pthread 创建线程打印 tid | g++ | pthread 实验 |
| D021 | 线程 ID | 对比 pthread id、Linux tid、pid | g++, strace | ID 对照表 |
| D022 | 互斥锁 | 用 pthread mutex 保护计数器 | g++ | mutex 实验 |
| D023 | 条件变量 | 用 pthread cond 写生产者消费者 | g++ | cond 实验 |
| D024 | 死锁 | 写两个锁反向获取的死锁例子，用 gdb 看线程 | gdb | 死锁调用栈 |
| D025 | 线程局部存储 | 阅读 `ThreadLocal.h`，写 `thread_local` 实验 | Codex, g++ | TLS 笔记 |
| D026 | 时间 API | 对比 `time`、`gettimeofday`、`clock_gettime` | g++ | 时间表 |
| D027 | timerfd | 写 timerfd 每秒触发程序 | g++, man | timerfd 实验 |
| D028 | eventfd | 写 eventfd 跨线程唤醒实验 | g++, man | eventfd 实验 |
| D029 | mmap 概念 | 写只读 mmap 文件实验 | g++ | mmap 笔记 |
| D030 | 资源限制 | 用 `ulimit -n` 看 fd 上限 | shell | fd 上限记录 |
| D031 | 端序 | 用小程序判断本机大小端 | g++ | 端序输出 |
| D032 | 字节序转换 | 调用 `htonl`、`ntohl`，解释网络字节序 | g++ | 转换实验 |
| D033 | man 手册 | 查 `man 2 epoll_wait`，摘录关键参数 | man | man 笔记 |
| D034 | strace 基础 | 用 strace 跟踪 hello 程序 | strace | 系统调用列表 |
| D035 | strace 网络 | 用 strace 跟踪 echo server 的 accept/read/write | strace | 调用摘要 |
| D036 | gdb 启动 | 用 `gdb --args` 启动 example | gdb | 断点记录 |
| D037 | gdb 断点 | 对 `TcpConnection::handleRead` 打断点 | gdb, Codex | 调用栈 |
| D038 | gdb 条件断点 | 只在特定连接名时断住 | gdb | 条件断点命令 |
| D039 | core dump | 开启 core，故意崩溃，分析 backtrace | gdb | core 分析 |
| D040 | 日志定位 | 用 `LOG_INFO` 加关键路径日志 | Codex | 日志 patch |

### E. TCP/IP 和 socket 编程

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| E001 | IP 地址 | 用 `ip addr` 查看本机地址，解释 lo 和 eth | shell | 地址笔记 |
| E002 | 端口 | 用 `ss -ltnp` 查看监听端口 | ss | 端口记录 |
| E003 | TCP 连接五元组 | 对一条连接记录本地/远端 IP、端口、协议 | ss | 五元组表 |
| E004 | socket 创建 | 写 `socket(AF_INET, SOCK_STREAM, 0)` 最小程序 | g++, man | socket fd |
| E005 | bind | 写服务端 bind 127.0.0.1:2007 | g++ | bind 实验 |
| E006 | listen | 调整 backlog，理解半连接/全连接队列概念 | ChatGPT, man | backlog 笔记 |
| E007 | accept | 写阻塞 accept echo server | g++ | 阻塞 echo |
| E008 | connect | 写客户端 connect 到服务端 | g++ | client 程序 |
| E009 | read/write | 用 read/write 收发文本 | g++ | echo 完整程序 |
| E010 | close | 客户端 close 后服务端 read 返回 0 | g++, strace | close 现象 |
| E011 | shutdown | 对比 `shutdown(SHUT_WR)` 和 `close` | g++ | 半关闭实验 |
| E012 | 三次握手 | 用 tcpdump 抓 SYN/SYN-ACK/ACK | tcpdump/Wireshark | 抓包截图或文本 |
| E013 | 四次挥手 | 抓 FIN/ACK 流程 | tcpdump/Wireshark | 抓包记录 |
| E014 | TIME_WAIT | 主动关闭端观察 TIME_WAIT | ss | 状态记录 |
| E015 | CLOSE_WAIT | 故意服务端不 close，观察 CLOSE_WAIT | ss | 状态记录 |
| E016 | SO_REUSEADDR | 复现端口重启失败，再设置 reuseaddr | g++ | 对比实验 |
| E017 | SO_REUSEPORT | 理解 muduo `kReusePort` 选项 | Codex, man | reuseport 笔记 |
| E018 | TCP_NODELAY | 写小包发送，理解 Nagle | ChatGPT, man | Nagle 笔记 |
| E019 | keepalive | 设置 SO_KEEPALIVE，知道它不是业务心跳 | man, ChatGPT | keepalive 笔记 |
| E020 | send buffer | 用 `getsockopt` 查看 SO_SNDBUF | g++ | buffer 大小 |
| E021 | recv buffer | 用 `getsockopt` 查看 SO_RCVBUF | g++ | buffer 大小 |
| E022 | 粘包概念 | 连续 send 两个消息，看服务端 read 可能一次收到 | g++ | 粘包实验 |
| E023 | 半包概念 | 发送大消息分段读取，理解 TCP 是字节流 | g++ | 半包实验 |
| E024 | 应用层协议 | 设计 length-header: 4 字节长度 + body | ChatGPT | 协议说明 |
| E025 | 大端长度头 | 用 `htonl` 编码长度，用 `ntohl` 解码 | g++ | 编解码函数 |
| E026 | 回显协议 | 用自己的 socket 写 length-header echo | g++ | 程序 |
| E027 | 非阻塞 connect | 写非阻塞 connect，处理 EINPROGRESS | g++, man | connect 实验 |
| E028 | 非阻塞 accept | 设置 listen fd 非阻塞，循环 accept 到 EAGAIN | g++ | accept 实验 |
| E029 | 非阻塞 read | 读到 EAGAIN 才停止 | g++ | read 实验 |
| E030 | 非阻塞 write | 写大 buffer，处理部分写 | g++ | partial write 实验 |
| E031 | 短写 | 限制 socket buffer，观察 write 返回小于请求长度 | g++ | 短写记录 |
| E032 | 对端重置 | 客户端异常退出，观察 ECONNRESET | g++, strace | reset 笔记 |
| E033 | DNS 基础 | 用 `getaddrinfo` 解析域名 | g++ | DNS 实验 |
| E034 | IPv4 sockaddr | 手写 `sockaddr_in` 初始化 | g++ | 结构体笔记 |
| E035 | IPv6 初步 | 读 `InetAddress` 对 IPv6 的支持 | Codex | IPv6 笔记 |
| E036 | 连接并发 | 用多个 nc 同时连接 echo，观察连接数 | nc, ss | 并发记录 |
| E037 | 请求响应模型 | 写一问一答 client/server | g++ | 程序 |
| E038 | 长连接 | 一个连接发送多条消息 | g++ | 长连接实验 |
| E039 | 心跳 | 给连接加定时 ping/pong | Codex | 心跳设计 |
| E040 | 超时 | 长时间无消息关闭连接 | Codex | idle timeout 实验 |
| E041 | HTTP 报文初步 | 用 nc 手写 GET 请求给 HTTP example | nc | 请求/响应文本 |
| E042 | WebSocket 区分 | 简单说明它和原始 TCP/HTTP 的关系 | ChatGPT | 关系笔记 |
| E043 | TLS 区分 | 说明 TLS 在 TCP 之上，muduo 本身未内建 TLS | ChatGPT | 关系笔记 |
| E044 | RPC 初步 | 阅读 `net/protorpc/README`，理解 RPC 是协议层 | Codex | RPC 笔记 |
| E045 | 序列化 | 用 protobuf 或手写结构编码一条消息 | g++/protoc | 编码实验 |

### F. I/O 多路复用和 Reactor

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| F001 | 阻塞模型缺陷 | 用单线程阻塞 echo 连接两个 client，观察互相影响 | g++, nc | 现象记录 |
| F002 | 每连接一线程 | 写 thread-per-connection echo | g++ | 对比程序 |
| F003 | select | 写 select echo，理解 fd_set 和最大 fd | g++ | select 程序 |
| F004 | poll | 写 poll echo，理解 pollfd 数组 | g++ | poll 程序 |
| F005 | epoll create | 写 `epoll_create1` 最小程序 | g++ | epoll fd |
| F006 | epoll_ctl ADD | 把 listen fd 加到 epoll | g++ | 代码 |
| F007 | epoll_wait | 等待新连接事件 | g++ | epoll accept |
| F008 | 水平触发 LT | 默认 LT 下不读完数据会反复触发 | g++ | LT 实验 |
| F009 | 边缘触发 ET | 设置 EPOLLET，必须读到 EAGAIN | g++ | ET 实验 |
| F010 | EPOLLIN | 读事件含义和触发条件 | man, g++ | 事件表 |
| F011 | EPOLLOUT | 只在有待发数据时关注可写事件 | g++ | writable 实验 |
| F012 | EPOLLERR/HUP | 断开连接观察错误/挂起事件 | g++, strace | 事件记录 |
| F013 | Channel 抽象 | 阅读 `Channel.h`，列出 fd、events、callbacks | Codex | 字段表 |
| F014 | Poller 抽象 | 阅读 `Poller.h`，理解接口和实现分离 | Codex | 类图 |
| F015 | EPollPoller 实现 | 阅读 `EPollPoller::poll`、`updateChannel` | Codex, gdb | 函数笔记 |
| F016 | activeChannels | 解释 poll 返回后如何填充活跃 Channel | Codex | 数据流图 |
| F017 | EventLoop | 阅读 `EventLoop::loop` 主循环 | Codex | while 循环图 |
| F018 | wakeupFd | 解释跨线程唤醒为什么需要 eventfd | Codex, ChatGPT | 唤醒图 |
| F019 | pendingFunctors | 用 `queueInLoop` 加任务并观察执行线程 | Codex, gdb | 线程记录 |
| F020 | runInLoop | 对比同线程和跨线程调用行为 | Codex | 对比表 |
| F021 | TimerQueue | 阅读 timerfd 和定时器集合 | Codex | 定时器图 |
| F022 | Reactor 模式角色 | 把 EventLoop/Channel/Poller 映射到 Reactor 模式 | ChatGPT, Codex | 模式图 |
| F023 | 事件分发 | 给 `Channel::handleEvent` 打断点 | gdb | 调用栈 |
| F024 | 回调链 | 从 epoll_wait 到业务 onMessage 画完整链路 | gdb, Codex | 调用链图 |
| F025 | 线程归属 | 解释一个 Channel 只能属于一个 EventLoop | Codex | 线程约束笔记 |
| F026 | one loop per thread | 写两个 EventLoopThread，打印 loop 所在线程 | Codex | 线程图 |
| F027 | 主从 Reactor | 解释 acceptor loop 和 io loop 的分工 | ChatGPT, Codex | 架构图 |
| F028 | 事件循环退出 | 调用 `loop.quit()` 并观察退出 | Codex | 退出实验 |
| F029 | 对比 libevent/libuv | 只做概念对比，不深入源码 | ChatGPT | 对比表 |
| F030 | mini reactor | 自己写 150 行以内 epoll reactor | g++ | `labs/net/mini_reactor.cc` |

### G. muduo/base 阅读任务

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| G001 | `Types.h` | 阅读基础类型别名和 string 定义 | Codex | 类型表 |
| G002 | `copyable.h` | 解释为什么有些类显式 copyable | Codex | 设计笔记 |
| G003 | `noncopyable.h` | 解释私有拷贝构造的 C++03 风格 | Codex | 现代改写版本 |
| G004 | `Atomic.h` | 阅读 AtomicInt32，写计数器实验 | Codex, g++ | 原子实验 |
| G005 | `Mutex.h` | 阅读 MutexLock 和 MutexLockGuard | Codex | RAII 锁图 |
| G006 | 线程安全注解 | 解释 `GUARDED_BY` 这类宏的作用 | Codex | 注解笔记 |
| G007 | `Condition` | 阅读条件变量封装 | Codex | wait/notify 图 |
| G008 | `CountDownLatch` | 写主线程等工作线程启动的实验 | Codex, g++ | latch 实验 |
| G009 | `Thread` | 阅读线程创建和回调保存 | Codex | Thread 生命周期图 |
| G010 | `CurrentThread` | 解释缓存 tid 的目的 | Codex | tid 笔记 |
| G011 | `ThreadPool` | 阅读任务队列和 worker 循环 | Codex | 线程池图 |
| G012 | `BlockingQueue` | 写生产者消费者，理解条件变量 | Codex, g++ | 队列实验 |
| G013 | `BoundedBlockingQueue` | 解释有界队列的两个条件变量 | Codex | 状态图 |
| G014 | `ThreadLocal` | 阅读 pthread_key 封装 | Codex | TLS 图 |
| G015 | `Singleton` | 阅读单例实现和线程安全 | Codex | 单例笔记 |
| G016 | `Timestamp` | 阅读时间戳存储单位和格式化 | Codex | 时间实验 |
| G017 | `Date` | 阅读日期计算，不深挖算法但能用 | Codex | API 笔记 |
| G018 | `TimeZone` | 了解时区文件和本地时间转换 | Codex | 时区笔记 |
| G019 | `FileUtil` | 阅读 append/read 文件封装 | Codex | 文件实验 |
| G020 | `LogStream` | 解释固定缓冲区和 `operator<<` | Codex | 日志流图 |
| G021 | `Logging` | 阅读日志宏到输出函数的路径 | Codex | 日志调用链 |
| G022 | `LogFile` | 阅读滚动日志条件 | Codex | 滚动策略表 |
| G023 | `AsyncLogging` | 画前端日志线程和后端写盘线程关系 | Codex | 异步日志图 |
| G024 | 双缓冲 | 解释 AsyncLogging 的 currentBuffer/nextBuffer | Codex | 双缓冲图 |
| G025 | `Exception` | 阅读保存 stack trace 的方式 | Codex | 异常笔记 |
| G026 | `ProcessInfo` | 运行测试查看 pid、hostname、threads | Codex | 进程信息记录 |
| G027 | `StringPiece` | 和 `std::string_view` 对比 | Codex, ChatGPT | 对比笔记 |
| G028 | `WeakCallback` | 理解弱回调防止对象已销毁仍被调用 | Codex | 生命周期图 |
| G029 | base tests | 每个 base 测试至少跑一次 | CTest | 测试结果表 |
| G030 | base 总结 | 写一页“muduo/base 提供了什么” | ChatGPT, Codex | `notes/base-summary.md` |

### H. muduo/net 核心阅读任务

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| H001 | `InetAddress` | 阅读 IP/port 封装，写 toIpPort 实验 | Codex | 地址笔记 |
| H002 | `Endian.h` | 阅读 host/network 字节序工具 | Codex | 字节序笔记 |
| H003 | `SocketsOps` | 阅读 socket 创建、bind、listen、accept 封装 | Codex | socket 调用表 |
| H004 | `Socket` | 解释 RAII 管理 socket fd | Codex | Socket 生命周期图 |
| H005 | `Acceptor` | 阅读构造函数如何创建 listen socket 和 Channel | Codex | acceptor 图 |
| H006 | `Acceptor::listen` | 找到开始监听和 enableReading 的时机 | Codex | 启动链路 |
| H007 | `Acceptor::handleRead` | 打断点观察新连接 fd 产生 | gdb, Codex | 调用栈 |
| H008 | `TcpServer` 构造 | 解释 loop、listenAddr、name、option | Codex | 构造参数表 |
| H009 | `TcpServer::start` | 画 start 到 listen 的链路 | Codex | start 图 |
| H010 | `TcpServer::newConnection` | 解释 TcpConnection 创建、命名、回调设置 | Codex | 新连接流程 |
| H011 | `ConnectionMap` | 观察连接加入和移除 map 的时机 | gdb, Codex | map 状态笔记 |
| H012 | `TcpConnection` 状态机 | 列出 connecting/connected/disconnecting/disconnected | Codex | 状态机图 |
| H013 | `TcpConnection::connectEstablished` | 解释连接建立后 enableReading | Codex | 调用链 |
| H014 | `TcpConnection::handleRead` | 解释 read 到 0、正数、负数分别做什么 | Codex | 分支表 |
| H015 | `TcpConnection::handleWrite` | 解释 outputBuffer 和 writeComplete | Codex | 写路径图 |
| H016 | `TcpConnection::send` | 对比 loop 线程内外 send 的路径 | Codex | send 图 |
| H017 | `TcpConnection::shutdown` | 解释优雅关闭与写缓冲区关系 | Codex | shutdown 笔记 |
| H018 | `TcpConnection::forceClose` | 解释强制关闭的使用场景 | Codex | 场景表 |
| H019 | `TcpConnection::handleClose` | 观察 closeCallback 如何回到 TcpServer | gdb, Codex | 关闭调用链 |
| H020 | 高水位回调 | 设置 highWaterMark，发送大数据触发 | Codex | 高水位实验 |
| H021 | `Buffer` prependable/readable/writable | 画三个 index 的关系 | Codex | Buffer 图 |
| H022 | `Buffer::append` | 写追加数据实验 | g++ | Buffer 实验 |
| H023 | `Buffer::retrieve` | 写读取并移动 readerIndex 实验 | g++ | Buffer 状态表 |
| H024 | `Buffer::readFd` | 解释 readv 和栈上 extra buffer | Codex | readv 图 |
| H025 | `Callbacks.h` | 列出所有回调类型和参数含义 | Codex | 回调表 |
| H026 | `Channel` 生命周期 | 解释 Channel 不拥有 fd，只负责事件 | Codex | ownership 笔记 |
| H027 | `Channel::enableReading` | 跟踪到 EventLoop updateChannel | gdb, Codex | 调用链 |
| H028 | `Channel::handleEvent` | 解释 read/write/close/error 回调顺序 | Codex | 分发图 |
| H029 | tie 机制 | 解释 `Channel::tie` 防止对象析构后回调 | Codex | 生命周期图 |
| H030 | `Poller` 基类 | 解释 map fd 到 Channel 的作用 | Codex | Poller 字段表 |
| H031 | `DefaultPoller` | 看环境变量如何选择 poller | Codex | 选择逻辑 |
| H032 | `EPollPoller::update` | 解释 ADD/MOD/DEL 的状态转换 | Codex | epoll_ctl 表 |
| H033 | `EPollPoller::fillActiveChannels` | 解释 epoll_event.data.ptr | Codex | 数据流图 |
| H034 | `PollPoller` | 阅读 poll 实现，对比 epoll | Codex | poll/epoll 对比 |
| H035 | `EventLoop` 构造 | 解释 poller、timerQueue、wakeupFd 初始化 | Codex | 构造流程 |
| H036 | `EventLoop::loop` | 逐行注释主循环 | Codex | 注释版笔记 |
| H037 | `EventLoop::quit` | 从其他线程 quit 是否安全，如何唤醒 | Codex | quit 笔记 |
| H038 | `EventLoop::runInLoop` | 写跨线程调用实验 | Codex | 线程输出 |
| H039 | `EventLoop::queueInLoop` | 解释 pendingFunctors 加锁和唤醒 | Codex | 队列图 |
| H040 | `EventLoop::doPendingFunctors` | 解释 swap vector 减少锁持有时间 | Codex | 并发笔记 |
| H041 | `Timer` | 阅读定时器对象字段 | Codex | Timer 字段表 |
| H042 | `TimerQueue` | 解释 timerfd、set、activeTimers | Codex | 定时器结构图 |
| H043 | `runAfter` | 在 echo 中加 10 秒后关闭服务或打印日志 | Codex | 实验记录 |
| H044 | `runEvery` | 每秒打印一次事件循环 iteration | Codex | 定时日志 |
| H045 | `cancel` | 创建定时器后取消，验证不触发 | Codex | cancel 实验 |
| H046 | `TcpClient` | 阅读客户端连接流程 | Codex | client 图 |
| H047 | `Connector` | 解释重试、状态、非阻塞 connect | Codex | connector 状态机 |
| H048 | `EventLoopThread` | 阅读线程启动后返回 loop 的同步机制 | Codex | latch/cond 图 |
| H049 | `EventLoopThreadPool` | 解释 round-robin 分配连接 | Codex | 分配图 |
| H050 | 多线程 echo | 设置 `server.setThreadNum(4)`，观察线程 ID | Codex, gdb | 线程分配记录 |
| H051 | `TcpServer` 线程安全边界 | 列出 start/removeConnection 哪些线程安全 | Codex | 线程安全表 |
| H052 | 连接生命周期总图 | 从 accept 到 erase connection 画完整图 | Codex, gdb | 生命周期图 |
| H053 | 消息读取总图 | 从 epoll_wait 到 onMessage 画完整图 | Codex, gdb | 读取链路图 |
| H054 | 消息发送总图 | 从 conn->send 到 writeComplete 画完整图 | Codex, gdb | 发送链路图 |
| H055 | 关闭总图 | 客户端 close 后服务端内部链路 | gdb, Codex | 关闭链路图 |
| H056 | 错误处理 | 触发 ECONNRESET，观察 handleError | strace, gdb | 错误链路 |
| H057 | HttpServer | 阅读 `net/http` 轻量 HTTP 结构 | Codex | HTTP 类图 |
| H058 | HttpRequest 解析 | 给 HTTP example 发请求，看解析结果 | nc, Codex | 请求解析笔记 |
| H059 | Inspector | 阅读 inspect 模块做运行时状态查看 | Codex | inspect 笔记 |
| H060 | protobuf codec | 阅读 ProtobufCodecLite，理解 length/checksum | Codex | codec 图 |

### I. examples 和项目练习

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| I001 | daytime | 跑 daytime server/client，解释协议 | make, nc | 运行记录 |
| I002 | time | 跑 time server/client，理解二进制时间 | make | 协议笔记 |
| I003 | discard | 跑 discard，观察只读不回 | nc | 日志 |
| I004 | chargen | 跑 chargen，观察持续发送 | nc, ss | 发送观察 |
| I005 | echo | 完成 echo 大写、连接计数、定时日志三个改动 | Codex | 修改记录 |
| I006 | pingpong | 跑 pingpong benchmark，理解吞吐测试 | make | 结果记录 |
| I007 | roundtrip | 跑 roundtrip，理解延迟测试 | make | 延迟记录 |
| I008 | idleconnection | 阅读 idle connection 管理 | Codex | 空闲连接图 |
| I009 | maxconnection | 阅读最大连接限制 | Codex | 限流笔记 |
| I010 | filetransfer | 阅读文件传输如何利用 Buffer | Codex | 传输流程 |
| I011 | socks4a | 了解代理协议和状态机写法 | Codex, ChatGPT | 状态机图 |
| I012 | chat/hub | 阅读广播和连接集合管理 | Codex | 广播图 |
| I013 | sudoku | 了解计算任务和网络任务如何结合 | Codex | 任务流 |
| I014 | memcached | 只读协议解析和状态机，不要求全懂业务 | Codex | parser 笔记 |
| I015 | protobuf | 跑 protobuf example，理解消息编解码 | protoc, make | 运行记录 |
| I016 | HTTP demo | 用浏览器或 curl 请求 HttpServer | curl | 响应记录 |
| I017 | 自写 line 协议 | 每行一条消息，回显行号 | Codex | `labs/muduo/line_server` |
| I018 | 自写 length-header 协议 | 4 字节长度头 + body | Codex | `labs/muduo/length_server` |
| I019 | 自写聊天室 | 多连接广播，支持 `/quit` | Codex | chat server |
| I020 | 自写 KV 服务 | 支持 `set key value`、`get key` | Codex | kv server |
| I021 | 自写 idle timeout | 30 秒无输入断开连接 | Codex | timeout server |
| I022 | 自写 echo client | 用 TcpClient 连 echo server | Codex | client |
| I023 | 自写压测脚本 | 多连接持续发送消息 | shell/python 可选 | 压测结果 |
| I024 | 自写协议测试 | 用单元测试测粘包半包解析 | g++/CTest | parser test |
| I025 | 项目复盘 | 选 3 个 example 写“业务层如何使用 muduo” | ChatGPT, Codex | 复盘文档 |

### J. 调试、测试、性能和工程能力

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| J001 | 单步执行 | 在 echo 的 onMessage 单步进入 `conn->send` | gdb | 调用栈 |
| J002 | 反向查调用 | 用 `rg "handleRead"` 找谁调用谁 | rg, Codex | 调用关系 |
| J003 | watchpoint | 观察 `TcpConnection::state_` 变化 | gdb | 状态变化记录 |
| J004 | 线程切换 | gdb 中 `info threads` 和 `thread apply all bt` | gdb | 线程栈 |
| J005 | 日志级别 | 修改日志级别，观察输出差异 | Codex | 日志记录 |
| J006 | 断言 | 找 `assertInLoopThread`，故意跨线程错误调用 | Codex | 断言现象 |
| J007 | 单元测试结构 | 阅读一个 base unittest 的写法 | Codex | 测试笔记 |
| J008 | 给 Buffer 加测试 | 写 append/retrieve/readableBytes 测试 | Codex, CTest | 测试文件 |
| J009 | 给协议解析加测试 | 构造半包、粘包、多包 | CTest | parser tests |
| J010 | ASan | 用 AddressSanitizer 编译一个越界实验 | g++ | ASan 报告 |
| J011 | TSan | 写数据竞争实验，用 ThreadSanitizer 检测 | clang++ | TSan 报告 |
| J012 | valgrind | 跑一个泄漏实验 | valgrind | 泄漏报告 |
| J013 | perf record | 对 pingpong 压测采样 | perf | perf.data |
| J014 | perf report | 找热点函数并写解释 | perf | 热点表 |
| J015 | flamegraph 可选 | 生成火焰图，理解调用栈聚合 | perf/flamegraph | svg |
| J016 | strace 时间 | 用 `-T -tt` 观察系统调用耗时 | strace | 耗时记录 |
| J017 | tcpdump 过滤 | 写 `tcp port 2007` 过滤表达式 | tcpdump | 抓包命令 |
| J018 | ss 状态 | 观察 ESTABLISHED/TIME-WAIT/CLOSE-WAIT | ss | 状态表 |
| J019 | fd 泄漏 | 故意不 close fd，用 lsof 观察增长 | lsof | 泄漏实验 |
| J020 | 压测变量 | 改线程数、连接数、消息大小，记录吞吐 | shell | 压测表 |
| J021 | 代码审查 | 让 Codex review 你的 line server | Codex | review 笔记 |
| J022 | 重构 | 把重复协议解析提取成类 | Codex | 重构 diff |
| J023 | 文档化 | 给你的 mini reactor 写 README | ChatGPT | README |
| J024 | 回归测试 | 每次改 Buffer 后跑相关测试 | CTest | 测试习惯 |
| J025 | 故障注入 | 客户端发非法长度、超大包、断开 | nc/custom client | 异常行为表 |

### K. 自己重写一个 mini muduo

| 编号 | 专门概念 | 具体任务 | 工具 | 验收产物 |
|---|---|---|---|---|
| K001 | mini Socket | 写 RAII socket fd 类 | g++ | `mini/Socket.h` |
| K002 | mini InetAddress | 封装 IP/port | g++ | `mini/InetAddress.h` |
| K003 | mini Buffer | 写 reader/writer index | g++ | `mini/Buffer.h` |
| K004 | mini Channel | 保存 fd、events、callbacks | g++ | `mini/Channel.h` |
| K005 | mini Poller | 包装 epoll_create/ctl/wait | g++ | `mini/Poller.cc` |
| K006 | mini EventLoop | 写 while 循环调 Poller | g++ | `mini/EventLoop.cc` |
| K007 | mini wakeup | 加 eventfd 跨线程唤醒 | g++ | 唤醒实验 |
| K008 | mini Acceptor | 监听并 accept 新连接 | g++ | acceptor |
| K009 | mini TcpConnection | 管理读写和关闭 | g++ | connection |
| K010 | mini TcpServer | 组合 Acceptor 和 ConnectionMap | g++ | server |
| K011 | mini TimerQueue | 用 timerfd 实现 runAfter | g++ | timer |
| K012 | mini EventLoopThread | 每个线程一个 loop | g++ | loop thread |
| K013 | mini ThreadPool | round-robin 分配连接 | g++ | thread pool |
| K014 | mini echo | 用 mini muduo 写 echo | g++ | echo server |
| K015 | mini line server | 用 mini muduo 写 line 协议 | g++ | line server |
| K016 | mini 测试 | 给 Buffer 和 Parser 写测试 | CTest | tests |
| K017 | mini 调试 | 用 gdb 跑一次完整调用链 | gdb | backtrace |
| K018 | mini strace | 用 strace 证明 epoll_wait/read/write | strace | 系统调用记录 |
| K019 | mini 对比 | 和 muduo 对比少了哪些健壮性处理 | ChatGPT, Codex | 对比表 |
| K020 | mini 总结 | 写“我如何从零实现 Reactor” | ChatGPT | 总结文档 |

## 5. 每个核心文件的阅读检查问题

读源码时不要只问“这段代码什么意思”，要问可验证的问题。

### `EventLoop`

- 这个对象在哪个线程创建，就必须在哪个线程 loop，代码如何保证？
- `loop()` 的 while 循环每轮做哪四件事？
- `pollReturnTime_` 为什么存在？
- `activeChannels_` 是谁填充的？
- `currentActiveChannel_` 解决什么调试或删除问题？
- 跨线程调用 `queueInLoop` 为什么要唤醒？
- `doPendingFunctors` 为什么先 swap 再执行？

### `Channel`

- Channel 拥有 fd 吗？如果不拥有，谁拥有？
- `events_` 和 `revents_` 区别是什么？
- `enableReading()` 最终如何进入 epoll_ctl？
- `tie()` 为什么能避免对象析构后仍触发回调？
- close/error/read/write 回调顺序为什么重要？

### `Poller` / `EPollPoller`

- 为什么有基类 Poller，而不是直接用 EPollPoller？
- fd 到 Channel 的 map 用来做什么？
- `epoll_event.data.ptr` 存的是什么？
- ADD/MOD/DEL 的判断依据是什么？
- poll 返回后如何把裸事件转成 Channel 列表？

### `TcpServer`

- 为什么 accept 总在 base loop 线程？
- `setThreadNum(0/1/N)` 分别表示什么？
- 新连接如何命名？
- `connections_` 的 key 是什么？
- 连接关闭时为什么不是直接 delete？

### `TcpConnection`

- 为什么继承 `enable_shared_from_this`？
- 状态机有哪些状态？
- 读到 0 为什么表示对端关闭？
- `send` 为什么要区分当前线程是不是 loop 线程？
- outputBuffer 什么时候增长，什么时候减少？
- highWaterMark 什么时候触发？
- shutdown 为什么要等输出缓冲区写完？

### `Buffer`

- prependable、readable、writable 三段分别是什么？
- 为什么 readerIndex 初始不是 0，而是 kCheapPrepend？
- retrieve 和 retrieveAll 区别是什么？
- `readFd` 为什么用 readv 和 extra buffer？
- Buffer 如何处理粘包和半包？它本身解决协议边界吗？

### `TimerQueue`

- 为什么用 timerfd，而不是 sleep？
- 定时器集合按什么排序？
- 重复定时器如何重新插入？
- cancel 时如何处理正在触发的定时器？
- timer callback 在哪个线程执行？

## 6. 推荐提问模板

你可以以后直接把这些问题发给 ChatGPT 或 Codex。

概念模板：

```text
我 C++ 基础较弱。请用 muduo 的某个真实代码位置解释 [概念]。
要求：先讲生活类比，再讲 C++ 最小例子，再讲 muduo 中为什么这样用，最后给我一个 20 行练习。
```

源码模板：

```text
请带我阅读 [文件路径]。
要求：按函数顺序讲，每个函数回答：谁调用它、它调用谁、在哪个线程执行、操作了哪些关键成员、可能出什么 bug。
```

调用链模板：

```text
请从 [起点函数] 追到 [终点函数]。
要求：列出每一步函数、文件路径、对象、线程、关键状态变化，并给一张 Mermaid 图。
```

实验模板：

```text
请给我设计一个最小实验来验证 [概念]。
要求：Linux 下可编译，少于 80 行，给编译命令、运行命令、预期输出、如何用 strace/gdb 观察。
```

复盘模板：

```text
我已经做完 [任务编号]，这是我的代码/输出：[粘贴]。
请检查我的理解是否正确，指出遗漏，并给下一个最小任务。
```

## 7. 最终验收标准

当你能做到下面这些，才算真正读懂 muduo：

1. 不看源码，能画出 muduo 的整体架构图。
2. 能从 `nc` 发一个字节开始，讲清楚到 `EchoServer::onMessage` 的完整路径。
3. 能从 `conn->send()` 开始，讲清楚数据如何进入 outputBuffer、何时关注 EPOLLOUT、何时触发 writeComplete。
4. 能解释连接建立、正常关闭、异常关闭、服务端主动关闭四种生命周期。
5. 能解释 one loop per thread 为什么是 muduo 的核心约束。
6. 能写一个自己的 `Buffer`，并通过粘包半包测试。
7. 能写一个极简 epoll reactor。
8. 能用 gdb 给 `TcpConnection::handleRead` 打断点并解释调用栈。
9. 能用 strace 证明 muduo 最终使用了 epoll、read、write、accept。
10. 能用 tcpdump 看懂一次 TCP 握手和挥手。
11. 能用 muduo 写一个带协议解析、超时、连接计数、优雅关闭的小服务。
12. 能指出 muduo 作为教学和现代生产框架之间的差异。
13. 能把 muduo 中旧式 C++11 写法改写成 C++17/20 风格，并说明为什么不一定要在原项目里这么改。
14. 能自己从零写出 mini muduo 的核心骨架。

## 8. 建议节奏

如果你每天 1 到 2 小时：

- 第 1 周：阶段 0 到 1，跑通 echo，理解最小使用方式。
- 第 2 到 5 周：阶段 2，集中补 C++，每天 5 到 8 个小概念。
- 第 6 到 8 周：阶段 3 到 5，集中做 Linux socket、epoll、Reactor 小实验。
- 第 9 到 12 周：阶段 6 到 9，系统读 muduo/net。
- 第 13 到 16 周：阶段 10 到 12，写协议服务和 mini muduo。
- 第 17 周之后：阶段 13，补现代 C++、性能、工程化和更复杂项目。

不要追求一天看很多文件。muduo 的难点不在代码行数，而在生命周期、线程归属和回调链。每次只抓住一条线：连接建立、消息读取、消息发送、连接关闭、定时器、跨线程唤醒。六条线打通之后，整个项目就会从“很多类”变成“一台机器”。

## 9. 2026-06-09 版执行规则

本节回应一个关键问题：第 4 章是“概念库存”，但真正学习不能按库存顺序从 A 刷到 K。库存是地图，每日任务单才是路线。你现在 C++ 和 TCP 都很早期，所以前 29 天只做“轻量源码接触”，不做深读；等 C++ 对象、引用、回调、智能指针、fd、socket 都铺好以后，再进入 `EventLoop`、`Channel`、`TcpConnection`。

### 9.1 时间总量

估算按你的时间安排计算：2026-06-09 到 2026-07-07 每天 2 小时；2026-07-08 到 2026-08-31 每天按 8.5 小时估算。

| 阶段 | 日期 | 每日时间 | 总时间 | 学习性质 |
|---|---:|---:|---:|---|
| P0 | 2026-06-09 到 2026-06-15 | 2h | 14h | 环境、工具、C++ 最小入口、echo 只看表层 |
| P1 | 2026-06-16 到 2026-06-22 | 2h | 14h | 类、对象、构造析构、引用、const、RAII |
| P2 | 2026-06-23 到 2026-06-29 | 2h | 14h | Linux fd、进程、线程、锁、系统调用观察 |
| P3 | 2026-06-30 到 2026-07-07 | 2h | 16h | socket/TCP 入门、阻塞 echo、第一次连到 muduo echo |
| P4 | 2026-07-08 到 2026-07-14 | 8.5h | 59.5h | C++ 回调、智能指针、模板、base 基础件 |
| P5 | 2026-07-15 到 2026-07-21 | 8.5h | 59.5h | TCP 字节流、非阻塞 socket、Buffer |
| P6 | 2026-07-22 到 2026-07-28 | 8.5h | 59.5h | poll/epoll、Channel、Poller、EventLoop 主循环 |
| P7 | 2026-07-29 到 2026-08-04 | 8.5h | 59.5h | Acceptor、TcpServer、TcpConnection 生命周期 |
| P8 | 2026-08-05 到 2026-08-11 | 8.5h | 59.5h | Thread、ThreadPool、AsyncLogging、并发基础 |
| P9 | 2026-08-12 到 2026-08-18 | 8.5h | 59.5h | TimerQueue、EventLoopThread、TcpClient、Connector |
| P10 | 2026-08-19 到 2026-08-25 | 8.5h | 59.5h | HTTP/protobuf/examples、测试、调试、性能 |
| P11 | 2026-08-26 到 2026-08-31 | 8.5h | 51h | mini muduo 复刻和总复盘 |
| 合计 | 2026-06-09 到 2026-08-31 |  | 525.5h | 形成完整 muduo 阅读能力 |

### 9.2 单项任务耗时规则

每日任务单里的每个动作都会给出分钟级预算。第 4 章概念库存中的编号任务，如果单独拿出来做，按下面规则估算：

| 任务类型 | 典型编号 | 单项预计时间 | 判断标准 |
|---|---|---:|---|
| 环境和命令确认 | A001-A020 | 20-45m | 能跑出命令、记录结果即可 |
| C++ 语法最小实验 | B001-B045、C001-C070 | 35-70m | 写一个可编译小程序，并能说出输出为什么这样 |
| Linux 系统调用实验 | D001-D040 | 35-80m | 要有 `man`、代码、`strace` 或日志证据 |
| TCP/socket 实验 | E001-E045 | 45-120m | 涉及 client/server 的任务通常更久 |
| epoll/Reactor 实验 | F001-F030 | 60-150m | 要画事件流或写可运行 reactor |
| muduo/base 阅读 | G001-G030 | 60-120m | 读代码、定位调用点、写小实验 |
| muduo/net 阅读 | H001-H060 | 75-180m | 要回答“谁调用、哪个线程、状态如何变化” |
| examples 项目练习 | I001-I025 | 90-240m | 跑通、修改、写笔记 |
| 调试测试性能 | J001-J025 | 60-180m | 要留下 gdb/strace/perf/测试结果 |
| mini muduo 复刻 | K001-K020 | 2-6h | 每项都是一个小模块，不要压缩 |

### 9.3 前置依赖顺序

读源码前先补语法。这个顺序是硬约束，不建议跳。

| 你想读的内容 | 必须先学会 | 对应任务 |
|---|---|---|
| `examples/simple/echo/main.cc` | 变量、对象创建、命名空间、构造函数、成员函数调用 | B004-B009、B024 |
| `examples/simple/echo/echo.h` | 类、private/public、组合、引用、const 成员函数、头文件保护 | B002、B005、B014-B016、B024 |
| `examples/simple/echo/echo.cc` | `std::bind`、placeholder、成员函数指针、`std::function`、回调 | C004、C008-C012 |
| `muduo/base/noncopyable.h` | 拷贝构造、拷贝赋值、访问控制、继承 | B011-B013、B023、B025 |
| `Mutex.h`、`Condition.h` | RAII、pthread mutex/cond、friend、宏、作用域析构 | B010、B036、D020-D024 |
| `Thread.h`、`ThreadPool.h` | `std::function`、`std::bind`、`std::move`、`unique_ptr`、条件变量 | C008-C018、D020-D024 |
| `Buffer.h` | `std::vector`、索引、不变量、指针、字节序、readv | B017、C032、D007-D012、E021-E025 |
| `Callbacks.h` | typedef、模板、shared_ptr、函数对象 | B038、C008、C018、C044 |
| `Channel.h` | 位标志、回调、`weak_ptr`、生命周期保护 | C008、C019、C020、F013 |
| `Poller.h`、`EPollPoller.cc` | 虚函数、map、epoll API、C struct、错误码 | B027-B028、C034、F005-F012 |
| `EventLoop.h/.cc` | `unique_ptr`、atomic、mutex、eventfd、timerfd、线程归属 | C017、C024、D025-D028、F017-F021 |
| `Acceptor.cc` | socket/bind/listen/accept、非阻塞 fd、回调 | E004-E010、E028、H005-H007 |
| `TcpServer.cc` | map、shared_ptr、unique_ptr、线程池、连接生命周期 | C017-C020、C034、H008-H011 |
| `TcpConnection.cc` | 状态机、Buffer、shared_from_this、非阻塞 read/write、关闭语义 | C020、E029-E032、H012-H020 |
| `TimerQueue.cc` | set、pair、timerfd、回调取消、时间戳 | C034、D027、H041-H045 |
| `EventLoopThreadPool.cc` | 线程、条件变量、vector unique_ptr、round-robin | C026-C029、G009-G013、H048-H050 |
| `HttpServer.cc` | HTTP 文本协议、Buffer 解析、boost::any 保存上下文 | C038、E041、H057-H058 |
| `ProtobufCodecLite.cc` | 长度头、序列化、校验、Buffer 编解码 | E024-E026、H060 |

### 9.4 源码文件语法预习表

读每个文件前，先把“语法门槛”扫掉。这个表就是你的源码预习单。

| 文件 | 先学语法 | 再看源码时只抓住一个问题 |
|---|---|---|
| `examples/simple/echo/main.cc` | 命名空间、栈对象、构造函数、成员函数 | 一个 echo server 是怎样被启动的 |
| `examples/simple/echo/echo.h` | 类声明、组合、private、const reference | `EchoServer` 为什么包一层 `TcpServer` |
| `examples/simple/echo/echo.cc` | `std::bind`、placeholder、回调参数、`Buffer*` | 收到消息后业务代码到底做了什么 |
| `muduo/base/noncopyable.h` | 继承、私有拷贝构造、禁止赋值 | muduo 如何表达“这个对象不能复制” |
| `muduo/base/copyable.h` | 空基类、语义标记 | 为什么有些类允许复制 |
| `muduo/base/Types.h` | `using`、模板、类型转换 | muduo 的基础类型和安全 down_cast |
| `muduo/base/Atomic.h` | 模板类、volatile/原子操作概念、typedef | 原子计数器如何被封装 |
| `muduo/base/Mutex.h` | RAII、宏、friend、pthread mutex | 加锁和解锁如何绑定对象生命周期 |
| `muduo/base/Condition.h` | 条件变量、锁关联、while 等待条件 | 线程如何睡眠和被唤醒 |
| `muduo/base/CountDownLatch.h/.cc` | 组合、条件变量、计数状态 | 主线程如何等子线程准备好 |
| `muduo/base/Thread.h/.cc` | `std::function`、`std::move`、pthread、shared_ptr | 一个 C++ 函数如何变成线程入口 |
| `muduo/base/ThreadPool.h/.cc` | deque、vector、unique_ptr、条件变量 | 任务如何进入队列并被工作线程取走 |
| `muduo/base/BlockingQueue.h` | 模板、deque、条件变量、move | 无界阻塞队列怎样避免忙等 |
| `muduo/base/BoundedBlockingQueue.h` | 模板、循环缓冲、两个条件变量 | 满队列和空队列分别怎么等待 |
| `muduo/base/Timestamp.h/.cc` | 值对象、静态工厂、比较运算 | 时间点如何表示和格式化 |
| `muduo/base/LogStream.h/.cc` | 模板、固定缓冲区、`operator<<` | 日志为什么不用 iostream |
| `muduo/base/Logging.h/.cc` | 宏、临时对象析构、函数指针 | 一条 `LOG_INFO` 如何输出 |
| `muduo/base/LogFile.h/.cc` | unique_ptr、文件封装、滚动策略 | 日志文件何时 flush 和 roll |
| `muduo/base/AsyncLogging.h/.cc` | unique_ptr、vector、move、双缓冲、atomic | 前端线程和后端日志线程如何交接数据 |
| `muduo/net/InetAddress.h/.cc` | C struct 包装、端口字节序、重载构造 | IP 和端口如何变成 socket 地址 |
| `muduo/net/Endian.h` | 内联函数、字节序转换 | 主机字节序和网络字节序如何转换 |
| `muduo/net/SocketsOps.h/.cc` | namespace、系统调用封装、errno | socket API 如何被统一包装 |
| `muduo/net/Socket.h/.cc` | RAII、fd 所有权、setsockopt | 谁负责关闭 socket fd |
| `muduo/net/Buffer.h/.cc` | vector、索引、不变量、readv、prepend | TCP 字节流如何暂存在内存里 |
| `muduo/net/Callbacks.h` | typedef、std::function、shared_ptr、模板 | muduo 的用户回调签名是什么 |
| `muduo/net/Channel.h/.cc` | 回调、weak_ptr、bitmask、对象非拥有关系 | fd 事件如何绑定到 C++ 回调 |
| `muduo/net/Poller.h/.cc` | 抽象基类、虚函数、map | EventLoop 为什么不直接依赖 epoll |
| `muduo/net/poller/EPollPoller.h/.cc` | epoll_event、vector、static_cast、错误处理 | epoll 返回的裸事件如何变回 Channel |
| `muduo/net/EventLoop.h/.cc` | unique_ptr、不完整类型、atomic、mutex、eventfd | 一个线程里的 Reactor 主循环怎么转 |
| `muduo/net/Acceptor.h/.cc` | socket listen、Channel、bind 回调 | 新连接 fd 是在哪里产生的 |
| `muduo/net/TcpServer.h/.cc` | map、shared_ptr、unique_ptr、线程池 | 新连接如何被包装成 TcpConnection |
| `muduo/net/TcpConnection.h/.cc` | enable_shared_from_this、状态机、Buffer、回调 | 一条 TCP 连接的生命周期如何闭合 |
| `muduo/net/Timer.h/.cc` | 回调、时间戳、重复间隔、序列号 | 一个定时任务保存哪些信息 |
| `muduo/net/TimerQueue.h/.cc` | set、pair、timerfd、取消逻辑 | 定时器如何被 EventLoop 驱动 |
| `muduo/net/EventLoopThread.h/.cc` | Thread、Condition、跨线程对象返回 | 子线程如何创建自己的 EventLoop |
| `muduo/net/EventLoopThreadPool.h/.cc` | vector、unique_ptr、round-robin | 新连接如何分配到 I/O 线程 |
| `muduo/net/TcpClient.h/.cc` | Connector、回调、连接重试 | 客户端连接和服务端连接有什么不同 |
| `muduo/net/Connector.h/.cc` | enable_shared_from_this、非阻塞 connect、重试定时器 | 连接失败后如何重试 |
| `muduo/net/http/*` | enum、map、状态机、文本解析 | HTTP 请求如何从 Buffer 中解析出来 |
| `muduo/net/protobuf/*` | 模板、protobuf、长度头、校验 | 二进制消息如何被拆包和组包 |

## 10. 每日任务单

规则：每天都交叉学习，避免“一个月只学语法，另一个月只学 TCP”。前 29 天每天 2 小时，比例是 C++ 70 分钟、Linux/TCP 30 分钟、muduo 轻量接触 20 分钟；从 2026-07-08 开始每天 8 到 9 小时，比例是语法补强 1.5 小时、系统/网络实验 2 小时、源码阅读 2.5 小时、编码/调试 1.5 小时、笔记复盘 1 小时。

### P0：2026-06-09 到 2026-06-15，先把路铺平

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-06-09 | 2h | 无 | 40m 用 Codex/shell 确认源码、WSL、`g++`、`cmake`；40m 用 ChatGPT 学“编译、链接、可执行文件”；25m 看 `README` 和 `build.sh`；15m 写笔记 | `notes/2026-06-09-env.md` |
| 2026-06-10 | 2h | 06-09 | 50m 学命名空间、头文件、include guard；30m 写 `labs/cpp/include_guard.cc`；25m 用 `rg` 找 muduo 的 include guard；15m 复盘 | include guard 小实验 |
| 2026-06-11 | 2h | 06-10 | 50m 学变量、函数、作用域、栈对象；30m 写 `Counter` 小程序；25m 只看 `examples/simple/echo/main.cc` 的对象创建；15m 画对象顺序 | echo main 对象图 |
| 2026-06-12 | 2h | 06-11 | 45m 学类、public/private、成员函数；35m 写 `Counter` 类；25m 看 `echo.h` 的类成员；15m 记下不懂语法 | `labs/cpp/class_counter.cc` |
| 2026-06-13 | 2h | 06-12 | 45m 学构造函数和成员初始化列表；30m 写构造/析构打印实验；30m 对照 `EchoServer::EchoServer`；15m 复盘 | 构造顺序笔记 |
| 2026-06-14 | 2h | 06-13 | 45m 学引用、const reference、指针；30m 写传值/引用/指针实验；30m 看 `onConnection(const TcpConnectionPtr& conn)`；15m 复盘 | 参数传递表 |
| 2026-06-15 | 2h | 06-14 | 40m 学 shell、`rg`、`grep` 差异；35m 搜索 `setMessageCallback`、`TcpServer`；30m 画 echo 表层调用图；15m 周复盘 | P0 复盘文档 |

### P1：2026-06-16 到 2026-06-22，C++ 对象和回调预热

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-06-16 | 2h | P0 | 45m 学拷贝构造和拷贝赋值；30m 写复制日志实验；25m 看 `noncopyable.h`；20m 复盘为什么网络对象不能乱复制 | noncopyable 笔记 |
| 2026-06-17 | 2h | 06-16 | 45m 学 RAII；35m 写 fd/FILE 自动关闭小类；25m 看 `Socket.h` 只看析构语义；15m 复盘 | RAII 小程序 |
| 2026-06-18 | 2h | 06-17 | 45m 学继承、组合、虚函数只到能读；30m 写组合与继承对比；25m 找 `TcpConnection : noncopyable`；20m 笔记 | 组合/继承对比 |
| 2026-06-19 | 2h | 06-18 | 50m 学 `std::function`；30m 写函数指针、lambda、function 三合一实验；25m 看 `Callbacks.h` 类型别名；15m 复盘 | function 实验 |
| 2026-06-20 | 2h | 06-19 | 50m 学 `std::bind`、`_1`、成员函数指针；35m 复刻 `EchoServer::onMessage` bind；20m 看 `echo.cc`；15m 复盘 | bind 参数表 |
| 2026-06-21 | 2h | 06-20 | 40m 学 lambda 捕获；35m 把一个 bind 小实验改成 lambda；25m 对比 muduo 仍用 bind 的历史原因；20m 复盘 | bind/lambda 对比 |
| 2026-06-22 | 2h | 06-21 | 40m 学 `std::move` 和移动语义表层；35m 写 string move 实验；25m 搜索 muduo 中 `std::move`；20m 周复盘 | P1 语法清单 |

### P2：2026-06-23 到 2026-06-29，Linux 地基

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-06-23 | 2h | P1 | 40m 学进程、PID、命令行参数；35m 写打印 pid 程序；25m 用 `ps` 看运行进程；20m 笔记 | PID 笔记 |
| 2026-06-24 | 2h | 06-23 | 45m 学文件描述符 fd；35m 写 `open/read/write/close` 复制文件；25m 看 `/proc/<pid>/fd`；15m 复盘 | fd 实验 |
| 2026-06-25 | 2h | 06-24 | 45m 学 errno、阻塞 read、EAGAIN；35m 写 pipe 阻塞/非阻塞实验；25m 查 `man 2 read`；15m 复盘 | EAGAIN 笔记 |
| 2026-06-26 | 2h | 06-25 | 40m 学线程和 pthread；35m 写两个线程打印 tid；25m 看 `CurrentThread.h` 名字即可；20m 复盘 | 线程 ID 表 |
| 2026-06-27 | 2h | 06-26 | 45m 学 mutex 和 lock_guard/RAII 锁；35m 写计数器加锁实验；25m 看 `Mutex.h` 的 `MutexLockGuard`；15m 复盘 | 锁实验 |
| 2026-06-28 | 2h | 06-27 | 45m 学条件变量 wait/notify；35m 写生产者消费者最小版；25m 看 `Condition.h`；15m 复盘 | cond 实验 |
| 2026-06-29 | 2h | 06-28 | 45m 学 `strace`；35m 跟踪 hello/fd 程序；25m 预告 muduo 会出现哪些系统调用；15m 周复盘 | P2 系统调用表 |

### P3：2026-06-30 到 2026-07-07，TCP 和 socket 入门

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-06-30 | 2h | P2 | 40m 学 IP、端口、五元组；30m 用 `ip addr`、`ss` 看本机网络；30m ChatGPT 解释 TCP 是字节流；20m 笔记 | 五元组笔记 |
| 2026-07-01 | 2h | 06-30 | 45m 学 `socket/bind/listen`；35m 写只监听不 accept 的服务端；25m 用 `ss -ltnp` 看端口；15m 复盘 | listen 实验 |
| 2026-07-02 | 2h | 07-01 | 45m 学 `accept/read/write/close`；45m 写阻塞 echo server；20m 用 `nc` 测试；10m 复盘 | 阻塞 echo |
| 2026-07-03 | 2h | 07-02 | 40m 学 connect 和 client；45m 写最小 TCP client；20m 连昨天的 echo；15m 复盘 | echo client |
| 2026-07-04 | 2h | 07-03 | 40m 学三次握手和四次挥手；35m 用 `tcpdump` 抓本地连接；25m 用 Wireshark 或文本记录包；20m 复盘 | 抓包记录 |
| 2026-07-05 | 2h | 07-04 | 45m 学 TCP 字节流、粘包、半包；35m 连续 send 两条消息观察 read；25m 设计 length-header；15m 复盘 | 粘包实验 |
| 2026-07-06 | 2h | 07-05 | 40m 学阻塞模型缺陷；35m 两个 client 连单线程阻塞服务；25m ChatGPT 解释为什么需要 I/O 多路复用；20m 复盘 | 阻塞缺陷笔记 |
| 2026-07-07 | 2h | 07-06 | 35m 复习 C++ 回调和 socket；45m 跑 muduo echo 或只定位可执行目标；25m 用 `strace` 观察 accept/read/write；15m 阶段复盘 | P3 复盘 |

### P4：2026-07-08 到 2026-07-14，进入强化节奏

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-07-08 | 8.5h | P3 | 1.5h C++ 智能指针入门；2h 写 shared/weak/unique 实验；2h 看 `Callbacks.h` 和 `TcpConnectionPtr`；1.5h gdb 跑 echo 表层；1.5h 笔记 | 智能指针图 |
| 2026-07-09 | 8.5h | 07-08 | 1.5h 学 `enable_shared_from_this`；2h 写生命周期实验；2h 预读 `TcpConnection.h` 只看成员；1.5h 画连接对象所有权；1.5h 复盘 | shared_from_this 笔记 |
| 2026-07-10 | 8.5h | 07-09 | 1.5h 学模板函数和模板类；2h 写 `BlockingQueue<T>` 极简版；2h 读 `BlockingQueue.h`；1.5h 跑相关 test；1.5h 笔记 | 模板队列实验 |
| 2026-07-11 | 8.5h | 07-10 | 1.5h 学 `std::atomic` 和数据竞争；2h 写 atomic/非 atomic 对比；2h 读 `Atomic.h`；1.5h 用 TSan 或日志观察；1.5h 复盘 | atomic 对比 |
| 2026-07-12 | 8.5h | 07-11 | 1.5h 学 `std::vector/deque/map/set`；2h 写容器增删查实验；2h 搜索 muduo 容器使用点；1.5h 解释 `ConnectionMap`；1.5h 笔记 | 容器使用表 |
| 2026-07-13 | 8.5h | 07-12 | 1.5h 学宏、断言、条件编译；2h 读 `Mutex.h` 注解宏；2h 写 RAII 锁实验；1.5h 跑 `Mutex_test`；1.5h 复盘 | Mutex 笔记 |
| 2026-07-14 | 8.5h | 07-13 | 1.5h 综合复习回调/指针/RAII；2h 读 `Thread.h/.cc`；2h 写 Thread 风格封装草稿；1.5h gdb 看线程；1.5h 周复盘 | P4 复盘 |

### P5：2026-07-15 到 2026-07-21，TCP 字节流和 Buffer

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-07-15 | 8.5h | P4 | 1h 复习 socket API；2h 写非阻塞 accept/read 到 EAGAIN；2h 读 `SocketsOps`；2h strace 对照；1.5h 笔记 | 非阻塞实验 |
| 2026-07-16 | 8.5h | 07-15 | 1.5h 学字节序和 sockaddr；2h 写 `htonl/ntohl` 实验；2h 读 `Endian.h`、`InetAddress`；1.5h 写地址转换测试；1.5h 复盘 | 地址/字节序笔记 |
| 2026-07-17 | 8.5h | 07-16 | 1.5h 学 RAII fd 所有权；2h 读 `Socket.h/.cc`；2h 写自己的 Socket 包装；1.5h 用 lsof 验证 close；1.5h 笔记 | mini Socket |
| 2026-07-18 | 8.5h | 07-17 | 1.5h 学 TCP 粘包半包和协议边界；2h 写 length-header parser；2h 读 `Buffer.h` 前半；1.5h 写 Buffer 索引图；1.5h 复盘 | Buffer 三段图 |
| 2026-07-19 | 8.5h | 07-18 | 1.5h 学 `readv` 和 extra buffer；2h 写 readv 小实验；2h 读 `Buffer::readFd`；1.5h 用 strace 观察；1.5h 笔记 | readv 笔记 |
| 2026-07-20 | 8.5h | 07-19 | 1.5h 学应用层协议测试；2h 给 length-header parser 写半包/粘包测试；2h 读 `Buffer` 测试；1.5h 跑测试；1.5h 复盘 | parser tests |
| 2026-07-21 | 8.5h | 07-20 | 1h 周复习；2h 修改 muduo echo 支持 line 协议；2h gdb 看 `Buffer` 状态；2h 写总结；1.5h 休整查漏 | P5 复盘 |

### P6：2026-07-22 到 2026-07-28，epoll、Channel、EventLoop

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-07-22 | 8.5h | P5 | 1h 学 select/poll/epoll 差异；2.5h 写 poll echo；2h 写 epoll listen demo；1.5h man/strace 对照；1.5h 笔记 | poll/epoll 对比 |
| 2026-07-23 | 8.5h | 07-22 | 1.5h 学 EPOLLIN/OUT/ERR/HUP；2h 写 EPOLLOUT 触发实验；2h 读 `EPollPoller.h/.cc`；1.5h 画 epoll_ctl 表；1.5h 复盘 | epoll 事件表 |
| 2026-07-24 | 8.5h | 07-23 | 1h 学 bitmask；2h 读 `Channel.h/.cc`；2h 写 mini Channel；2h gdb 断 `Channel::handleEvent`；1.5h 笔记 | Channel 分发图 |
| 2026-07-25 | 8.5h | 07-24 | 1h 学抽象基类/虚函数复习；2h 读 `Poller.h/.cc`；2h 对比 `PollPoller` 与 `EPollPoller`；2h 画类图；1.5h 复盘 | Poller 类图 |
| 2026-07-26 | 8.5h | 07-25 | 1.5h 学 eventfd 和跨线程唤醒；2h 写 eventfd 实验；2.5h 读 `EventLoop` 构造和 wakeup；1h strace；1.5h 笔记 | wakeup 图 |
| 2026-07-27 | 8.5h | 07-26 | 1h 学主循环模式；2.5h 逐行读 `EventLoop::loop`；2h gdb 追一次 activeChannels；1.5h 画主循环；1.5h 复盘 | EventLoop 主循环图 |
| 2026-07-28 | 8.5h | 07-27 | 1h 学 pending functors；2h 读 `runInLoop/queueInLoop`；2h 写跨线程投递实验；2h 画线程归属图；1.5h 周复盘 | P6 复盘 |

### P7：2026-07-29 到 2026-08-04，TcpServer 和 TcpConnection

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-07-29 | 8.5h | P6 | 1h 复习 socket listen；2h 读 `Acceptor.h/.cc`；2h gdb 看新连接 fd；2h 画 Acceptor 到 TcpServer；1.5h 笔记 | 新连接入口图 |
| 2026-07-30 | 8.5h | 07-29 | 1h 复习 map/shared_ptr；2.5h 读 `TcpServer::start/newConnection`；2h 跑 echo 看连接命名；1.5h 画 ConnectionMap；1.5h 复盘 | TcpServer 流程 |
| 2026-07-31 | 8.5h | 07-30 | 1h 学状态机画法；2.5h 读 `TcpConnection.h`；2h 列状态和成员；1.5h gdb 看 `connectEstablished`；1.5h 笔记 | TcpConnection 状态机 |
| 2026-08-01 | 8.5h | 07-31 | 1h 复习 Buffer；2.5h 读 `TcpConnection::handleRead`；2h 用 nc 触发读到正数/0/错误；1.5h strace；1.5h 复盘 | 读路径分支表 |
| 2026-08-02 | 8.5h | 08-01 | 1h 学非阻塞写和短写；2.5h 读 `sendInLoop/handleWrite`；2h 做大包发送实验；1.5h 画 outputBuffer；1.5h 笔记 | 写路径图 |
| 2026-08-03 | 8.5h | 08-02 | 1h 学 TCP 关闭语义；2.5h 读 `shutdown/handleClose/removeConnection`；2h 抓 FIN 和 close 调用栈；1.5h 画关闭链路；1.5h 复盘 | 关闭链路图 |
| 2026-08-04 | 8.5h | 08-03 | 1h 周复习；2h 从 nc 发 1 字节追到 onMessage；2h 从 conn->send 追到 write；2h 写两张完整调用链；1.5h 周复盘 | P7 复盘 |

### P8：2026-08-05 到 2026-08-11，base 并发和日志

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-08-05 | 8.5h | P7 | 1.5h 复习条件变量；2h 读 `CountDownLatch`；2h 写启动同步实验；1.5h 跑 test；1.5h 笔记 | latch 图 |
| 2026-08-06 | 8.5h | 08-05 | 1h 复习模板队列；2.5h 读 `BlockingQueue` 和 `BoundedBlockingQueue`；2h 写生产者消费者；1.5h 跑测试；1.5h 复盘 | 队列对比 |
| 2026-08-07 | 8.5h | 08-06 | 1h 复习 function/move；2.5h 读 `ThreadPool`；2h 写任务队列实验；1.5h gdb 看 worker；1.5h 笔记 | ThreadPool 图 |
| 2026-08-08 | 8.5h | 08-07 | 1.5h 学日志流和 operator<<；2h 读 `LogStream`；2h 写 FixedBuffer 小实验；1.5h 跑 LogStream 测试；1.5h 复盘 | LogStream 笔记 |
| 2026-08-09 | 8.5h | 08-08 | 1h 学宏临时对象析构；2.5h 读 `Logging`；2h 追 `LOG_INFO` 到输出；1.5h 改日志格式小实验；1.5h 笔记 | 日志调用链 |
| 2026-08-10 | 8.5h | 08-09 | 1h 学双缓冲；2.5h 读 `AsyncLogging`；2h 画前端/后端线程；1.5h 跑 AsyncLogging_test；1.5h 复盘 | 异步日志图 |
| 2026-08-11 | 8.5h | 08-10 | 1h 复习 base；2h 读 `Timestamp/ProcessInfo/Exception`；2h 跑 base tests；2h 写 base 总结；1.5h 周复盘 | P8 复盘 |

### P9：2026-08-12 到 2026-08-18，定时器、线程池化 Reactor、客户端

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-08-12 | 8.5h | P8 | 1h 学 timerfd；2h 写 timerfd 每秒触发；2.5h 读 `Timer.h`、`TimerQueue.h`；1.5h 画数据结构；1.5h 笔记 | timerfd 实验 |
| 2026-08-13 | 8.5h | 08-12 | 1h 学 set 排序和 pair；2.5h 读 `TimerQueue.cc` add/getExpired/reset；2h 跑 TimerQueue test；1.5h gdb 看过期定时器；1.5h 复盘 | TimerQueue 图 |
| 2026-08-14 | 8.5h | 08-13 | 1h 学取消语义；2h 读 `TimerQueue::cancel`；2h 写 runAfter/runEvery/cancel 实验；2h 改 echo 加定时连接数；1.5h 笔记 | 定时器实验 |
| 2026-08-15 | 8.5h | 08-14 | 1h 复习线程启动同步；2.5h 读 `EventLoopThread`；2h 写一个 loop 子线程实验；1.5h gdb 看线程；1.5h 复盘 | EventLoopThread 图 |
| 2026-08-16 | 8.5h | 08-15 | 1h 学 round-robin；2.5h 读 `EventLoopThreadPool`；2h 设置 echo `setThreadNum(4)`；1.5h 观察连接分配；1.5h 笔记 | 多线程分配表 |
| 2026-08-17 | 8.5h | 08-16 | 1h 学非阻塞 connect；2.5h 读 `Connector`；2h 写 connect EINPROGRESS 实验；1.5h strace；1.5h 复盘 | Connector 状态机 |
| 2026-08-18 | 8.5h | 08-17 | 1h 复习客户端流程；2.5h 读 `TcpClient`；2h 写 muduo echo client；1.5h 追 client 调用链；1.5h 周复盘 | P9 复盘 |

### P10：2026-08-19 到 2026-08-25，协议、examples、测试和性能

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-08-19 | 8.5h | P9 | 1h 学 HTTP 请求格式；2h 读 `net/http` Request/Context；2h 用 nc/curl 请求 HttpServer；2h 画解析状态机；1.5h 笔记 | HTTP 状态机 |
| 2026-08-20 | 8.5h | 08-19 | 1h 学 boost::any 上下文；2h 读 `HttpServer`；2h 改 HTTP 回调输出路径和 headers；2h 写测试请求；1.5h 复盘 | HTTP demo |
| 2026-08-21 | 8.5h | 08-20 | 1h 学 protobuf/序列化概念；2.5h 读 `ProtobufCodecLite`；2h 理解长度头和 checksum；1.5h 跑或静态分析 protobuf example；1.5h 笔记 | protobuf codec 图 |
| 2026-08-22 | 8.5h | 08-21 | 1h 学状态机协议；2h 阅读 socks4a 或 idleconnection；2h 写自己的 line server；2h 做非法输入测试；1.5h 复盘 | line server |
| 2026-08-23 | 8.5h | 08-22 | 1h 学单元测试组织；2h 给 Buffer/parser 写测试；2h 跑 CTest；2h 用 ASan 查一个故意越界；1.5h 笔记 | tests + ASan |
| 2026-08-24 | 8.5h | 08-23 | 1h 学性能指标吞吐/延迟；2h 跑 pingpong/roundtrip；2h 用 perf 或简单计时看热点；2h 记录不同线程数；1.5h 复盘 | 压测表 |
| 2026-08-25 | 8.5h | 08-24 | 1h 总复习；2h 选 3 个 examples 写业务层使用方式；2h 让 Codex review 你的 server；2h 修一个问题；1.5h 周复盘 | P10 复盘 |

### P11：2026-08-26 到 2026-08-31，复刻 mini muduo

| 日期 | 时长 | 前置 | 当日任务和工具 | 产物 |
|---|---:|---|---|---|
| 2026-08-26 | 8.5h | P10 | 1h 设计 mini muduo 目录；2h 写 `InetAddress`、`Socket`；2h 写 `Buffer`；2h 单元测试；1.5h 笔记 | mini 基础类 |
| 2026-08-27 | 8.5h | 08-26 | 1h 复习 Channel/Poller；2.5h 写 `Channel`；2.5h 写 `EPollPoller`；1h 编译调试；1.5h 笔记 | mini poller |
| 2026-08-28 | 8.5h | 08-27 | 1h 复习 EventLoop；3h 写 `EventLoop`、eventfd wakeup；2h 写 `runInLoop/queueInLoop`；1h strace；1.5h 复盘 | mini EventLoop |
| 2026-08-29 | 8.5h | 08-28 | 1h 复习 Acceptor/TcpServer；2h 写 `Acceptor`；2.5h 写 `TcpConnection` 读写关闭；1.5h 写 `TcpServer`；1.5h 笔记 | mini TcpServer |
| 2026-08-30 | 8.5h | 08-29 | 1h 复习 Timer/ThreadPool；2h 加简单 Timer；2h 加 EventLoopThread 或简化线程池；2h 写 echo/line server；1.5h 测试 | mini echo/line |
| 2026-08-31 | 8.5h | 08-30 | 2h 跑完整测试和 strace；2h 写“muduo 六条主线”总图；2h 对比 mini muduo 和原 muduo 缺失点；1.5h 整理笔记；1h 制定下一阶段 | 最终复盘 |

## 11. 每周复盘问题

每周最后一天必须回答这些问题，答不上来就不要急着进入下一周。

| 周期 | 必答问题 |
|---|---|
| P0 | 我能不能解释一个 C++ 程序从 `.cc` 到可执行文件发生了什么？ |
| P1 | 我能不能解释 `EchoServer` 的构造函数、成员对象、回调绑定？ |
| P2 | 我能不能解释 fd、进程、线程、锁、条件变量分别解决什么问题？ |
| P3 | 我能不能自己写一个阻塞 echo，并解释 TCP 是字节流？ |
| P4 | 我能不能解释 `shared_ptr`、`weak_ptr`、`std::function` 为什么是 muduo 必需语法？ |
| P5 | 我能不能解释 `Buffer` 三段索引和粘包半包？ |
| P6 | 我能不能从 epoll_wait 讲到 Channel 回调？ |
| P7 | 我能不能讲清连接建立、读、写、关闭四条链路？ |
| P8 | 我能不能解释 muduo/base 如何支撑线程、锁、日志？ |
| P9 | 我能不能解释定时器、I/O 线程池、客户端重连？ |
| P10 | 我能不能基于 muduo 写一个小协议服务并测试？ |
| P11 | 我能不能自己写出 mini reactor，并说明它比 muduo 少了什么？ |

## 12. 学习时的暂停规则

如果当天遇到下面任意情况，先暂停源码阅读，回到前置任务补洞。

| 卡住现象 | 立刻补的内容 |
|---|---|
| 看不懂 `const TcpConnectionPtr&` | 补引用、const、shared_ptr、typedef |
| 看不懂 `std::bind(&X::f, this, _1)` | 补成员函数指针、bind、placeholder、function |
| 看不懂 `std::move` 后对象去哪了 | 补左值/右值、移动构造、unique_ptr |
| 看不懂 `enable_shared_from_this` | 补 shared_ptr 控制块、weak_ptr、生命周期 |
| 看不懂 `MutexLockGuard lock(mutex_)` | 补 RAII、构造析构、作用域 |
| 看不懂 `epoll_event.data.ptr` | 补 C struct、void 指针、static_cast、epoll API |
| 看不懂 `read` 返回 0 | 补 TCP 关闭、EOF、FIN |
| 看不懂为什么有 outputBuffer | 补非阻塞写、短写、EPOLLOUT |
| 看不懂 `queueInLoop` 为什么唤醒 | 补 eventfd、线程归属、pending functors |
| 看不懂 TimerQueue 的 set | 补 pair、set 排序、时间戳、timerfd |

这个计划的核心不是把 426 个概念机械刷完，而是在正确的时间学正确的概念。你每次读源码前都应该先问：这个文件用了哪些语法、依赖哪些操作系统概念、我是否已经做过最小实验。答案是“是”，再读源码；答案是“否”，先补实验。
