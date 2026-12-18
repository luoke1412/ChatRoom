# reactor 单测（进度跟踪）

20 个文件 = 20 个关卡。顺序就是项目推进顺序：
协议 → 线程池 → 业务层 → 网络层 → Redis 连接池。

**跑绿一个，勾一个。这张表就是进度。**

| 文件 | 测什么 | 被测模块 | 前置 / 备注 | 状态 |
| :--- | :--- | :--- | :--- | :---: |
| test01 | 序列化 ↔ 反序列化往返 | myProto | — | ☐ |
| test02 | 字节布局、大端序、定长稳定 | myProto | — | ☐ |
| test03 | 边界与恶意输入（ASan 抓越界） | myProto | — | ☐ |
| test04 | 线程池基本执行、不丢不重 | threadPool | 构造要 Server+Service，会 bind 9005 | ☐ |
| test05 | 并发提交、数据竞争（TSan） | threadPool | — | ☐ |
| test06 | 析构/关闭干净、不卡死 | threadPool | 用 `timeout 10` 跑 | ☐ |
| test07 | 注册/登录/非法类型的状态流转 | Service | 登录校验现在是桩 res=1 | ☐ |
| test08 | 名字↔fd 两表一致性（行为侧） | Service | — | ☐ |
| test09 | 私聊转发、广播、伪造发送者 | Service | socketpair 观察 | ☐ |
| test10 | QUIT ≠ 断开 | Service | — | ☐ |
| test11 | send_msg 完整发送；定长收包 | Server | 收包逻辑焊在 run() 里，需先抽函数 | ☐ |
| test12 | 断连回调接线 | Server | 回调在 run() 里，需先抽函数 | ☐ |
| test13 | 单连接建连/认证/探活/销毁 | RedisConnection | 本地 Redis 在跑 | ☐ |
| test14 | DAO 正常路径（SET/GET/LPush/HSET…） | RedisDAO | 键用 `test:` 前缀 | ☐ |
| test15 | DAO 错误路径、二进制安全 | RedisDAO | — | ☐ |
| test16 | 借出与归还（RAII 闭环） | RedisConnectionPool | 配置文件路径；单例 | ☐ |
| test17 | 池空/上限/排队唤醒（含 TSan） | RedisConnectionPool | — | ☐ |
| test18 | 空闲回收 | RedisConnectionPool | 需要 test/config_test.json | ☐ |
| test19 | 心跳检测、死连接替换 | RedisConnectionPool | 需要 test/config_test.json | ☐ |
| test20 | Redis 挂掉与恢复、不拖死线程 | RedisConnectionPool | 手动停/启 Redis | ☐ |

---

## 怎么构建 / 运行

```bash
cd test/
make test01        # 构建单个（输出 ./test01）
./test01           # 运行，最后一行是 passed/failed
make all           # 全部构建（代码没修好之前编不过，正常）
make clean
```

默认编译选项已带 ASan + UBSan：

```
-std=c++17 -g -O0 -Wall -Wextra -fsanitize=address,undefined
```

多线程测试换 TSan（**和 ASan 不能同时开**）：

```bash
make test17 CXXFLAGS="-std=c++17 -g -O1 -Wall -Wextra -fsanitize=thread"
./test17
```

内存泄漏：ASan 默认带 LeakSanitizer，程序退出时自动报。只想看泄漏：

```bash
ASAN_OPTIONS=detect_leaks=1 ./test16
```

## 写测试的规矩

1. **先写一个会红的用例，再改代码让它绿。** 先红后绿，才知道测试真的在测东西。
2. 一个文件只测一个模块的一类行为；一个用例只验证一件事。
3. 期望值从「设计决定」来，不从「现在的输出」来——
   现在的输出是错的，照抄它只会把 bug 固化成验收标准。
4. 先在代码里观察（打印、断点），确认实际行为，再把**应该**的行为写成断言。
   两者不一致的地方，就是 bug 或设计没想清楚。
5. 测试里用的键统一 `test:` 前缀，用完删掉。

## 当前待确认（回答后我再改测试）

1. `handleRegister` / `handleLogin` 里的 `res=1` 是有意的桩吗？
   DB 什么时候接？——决定 test07/08 里「登录失败」类用例现在能不能写。
2. threadPool 构造要 `Service&`，Service 构造要 `Server&`（还会真 bind 9005）。
   维持「测试里构造真对象 + socketpair 观察」，还是把依赖抽成接口？
   后者好测，但建议等 Redis 池修完再动。
3. 池子没有读当前连接数的公开接口，test18/19 只能靠行为和日志观察。
   要不要加一个只读的 `getStats()`（只为观测，不参与业务）？
4. 同一用户名多端登录：顶号 / 拒绝 / 多端并存，定哪个？（test08 用例 5 等着）

## 路径说明

- 协议/线程池/业务层/网络层的测试：链接 `../*.cpp`，头文件 `-I..`
- Redis 池的测试：链接 `../../../../redis/RedisConnection/src/*.cpp`，
  头文件加 `-I../../../../redis/RedisConnection{-include,}`，hiredis 在 `/usr/local`
- 等池子并进 server 以后，Makefile 里 `REDIS_DIR` 改一行就行，测试文件不用动
