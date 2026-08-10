# AIP-CPP

[AIP](https://gitee.com/omni-kit/aip) (Agent Interaction Protocol) 的 C++ 实现，完整移植 Go 版 AIP 核心引擎及全部 27 条指令。

## 项目简介

AIP-CPP 是一个标准化、可扩展的 AI 代理交互协议引擎的 C++ 实现。它定义了统一的操作指令文本格式，使 AI 模型能够通过结构化的文本命令执行文件管理、系统调用、网络请求、知识库操作等任务。

## 项目结构

```
aip-cpp/
├── src/
│   ├── engine/          ← 核心引擎 (9个头文件 + 9个实现)
│   │   ├── common.h/cpp       - 工具函数 (ID/Hash校验)
│   │   ├── executor.h/cpp     - 指令执行器
│   │   ├── global.h/cpp       - 全局单例 (Meyer's Singleton)
│   │   ├── marshal.h/cpp      - AIP格式序列化器
│   │   ├── params.h/cpp       - 参数解析 (支持哨兵块)
│   │   ├── register.h/cpp     - 指令注册与白名单
│   │   ├── result.h/cpp       - 统一结果结构
│   │   ├── truncate.h/cpp     - 结果截断管控
│   │   └── workspace.h/cpp    - 工作区路径管理
│   │
│   ├── commands/         ← 27条指令实现
│   │   ├── make_command.cpp       - 创建文件/目录
│   │   ├── read_command.cpp       - 读取文件
│   │   ├── write_command.cpp      - 写入文件
│   │   ├── delete_command.cpp     - 删除文件/目录
│   │   ├── list_command.cpp       - 列出目录
│   │   ├── append_command.cpp     - 追加内容
│   │   ├── copy_command.cpp       - 复制文件/目录
│   │   ├── move_command.cpp       - 移动文件/目录
│   │   ├── rename_command.cpp     - 重命名
│   │   ├── stat_command.cpp       - 文件元信息
│   │   ├── tree_command.cpp       - 目录树
│   │   ├── insert_command.cpp     - 插入内容
│   │   ├── find_command.cpp       - 查找文件
│   │   ├── replace_command.cpp    - 替换内容
│   │   ├── pipe_command.cpp       - 管道保存
│   │   ├── regex_command.cpp      - 正则匹配
│   │   ├── length_command.cpp     - 计算长度
│   │   ├── uname_command.cpp      - 系统信息
│   │   ├── config_command.cpp     - 配置管理
│   │   ├── workspace_command.cpp  - 工作区管理
│   │   ├── chmod_command.cpp      - 文件权限
│   │   ├── chown_command.cpp      - 文件归属
│   │   ├── execute_command.cpp    - 执行系统命令
│   │   ├── terminal_command.cpp   - 终端执行
│   │   ├── daemon_command.cpp     - 后台进程管理
│   │   ├── when_command.cpp       - 条件执行
│   │   ├── run_command.cpp        - 运行指令文件
│   │   ├── fetch_command.cpp      - HTTP请求
│   │   ├── ftp_command.cpp        - FTP远程管理
│   │   ├── ssh_command.cpp        - SSH远程管理
│   │   ├── task_command.cpp       - 任务管理
│   │   ├── knowledge_command.cpp  - 知识库管理
│   │   ├── zip_command.cpp        - 压缩
│   │   ├── unzip_command.cpp      - 解压
│   │   └── sys_power_command.cpp  - 系统电源管理
│   │
│   ├── configure/         ← 配置管理 (YAML)
│   │   ├── configure.h
│   │   └── configure.cpp
│   │
│   └── logger/            ← 日志系统
│       ├── logger.h
│       └── logger.cpp
│
├── config/
│   └── app.yaml           ← 运行时配置
│
├── test/
│   ├── test_full.cpp      ← 完整功能测试 (45项)
│   ├── test_stress.cpp    ← 压力测试 (10大类)
│   └── test_aip.exe       ← 编译产物
│
├── CMakeLists.txt         ← CMake构建配置
├── compile.bat            ← 一键编译+测试脚本
└── README.md              ← 项目说明
```

## 快速开始

### 环境要求
- C++17 编译器 (MinGW-w64 / GCC 7+ / MSVC 2019+)
- 可选：yaml-cpp (配置文件解析，内建简易解析器可替代)

### 编译
```bash
# Windows (MinGW)
cd aip-cpp
.\compile.bat

# 或手动编译
g++ -std=c++17 -I./src \
    ./test/test_full.cpp \
    ./src/engine/*.cpp \
    ./src/commands/*.cpp \
    ./src/configure/*.cpp \
    ./src/logger/*.cpp \
    -o ./test/test_aip.exe
```

### 运行测试
```bash
# 功能测试 (45项)
.\test\test_aip.exe

# 压力测试 (10大类)
.\stress.bat
```

## AIP 指令格式

所有指令遵循统一格式：`namespace.command#id:主参数`

### 单行参数
```
make#m1:./test.txt
text@hash:
content
hash
```

### 指令返回格式
```
id:m1
code:20
text:success
data:./test.txt
```

状态码：`20` 成功，`21` 截断，`40~49` 客户端错误，`50~59` 服务端异常

## 核心特性

| 特性 | 描述 |
|------|------|
| 统一指令协议 | 所有操作通过 `command#id:参数` 标准格式 |
| 跨平台 | Windows / Linux 双平台支持 |
| 28条内置指令 | 文件系统、系统执行、网络请求、知识库等 |
| 多行哨兵块 | 支持多行参数内容的安全解析 |
| 结果截断 | 自动控制输出大小，防止溢出 |
| 白名单机制 | 可限制允许执行的指令集 |
| 并发安全 | 使用互斥锁保护共享状态 |
| 单例引擎 | Meyer's Singleton 确保全局唯一实例 |

## 与 Go 版对比

| | AIP (Go) | AIP-CPP |
|------|----------|---------|
| 语言 | Go 1.26+ | C++17 |
| 指令数量 | 28条 | 27条 (无chat) |
| 编码支持 | UTF-8/16/GBK/Big5 | UTF-8 |
| WebSocket | 内置 | 待实现 |
| 配置格式 | YAML | YAML/简易解析器 |
| 编译产物 | 单一exe | 单一exe |

## 开发指南

### 添加新指令
1. 在 `src/commands/` 创建 `new_command.cpp`
2. 继承 `engine::Command` 并实现 `execute()`
3. 在静态注册器中注册：`engine::getDefaultRegister().registerCommand("name", ...)`
4. 更新 `compile.bat` 加入源文件

### 代码规范
- C++17 标准，不使用非标扩展
- 每个命令文件自包含，互不依赖
- 使用命名空间隔离：`aip::engine`, `aip::commands`
- 错误码严格遵循 AIP 状态码体系

## 许可证

本项目基于 [MIT License](LICENSE) 开源。

## 仓库地址

https://gitee.com/omni-kit/aip-cpp.git