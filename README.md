# CuaDB

用 C++ 从零实现的小型关系型数据库。目标链路：页缓存 → B+ 树 → SQL 前端 → Lua 扩展，
最终支持在查询条件中调用 Lua 脚本，使过滤条件可以引用外部资源的结果。

## 目录结构

```
include/        头文件：页布局与节点、表与迭代器、SQL 语句、元命令
src/main.cpp    程序入口与 REPL
tool/           独立的落盘检查工具
test/           测试工程
```

## 构建

依赖：CMake ≥ 3.10、支持 C++20 的编译器（GCC 13 及以上；Windows 可用 MSYS2 或 MSVC）。

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./bin/CuaDB test.db
```

## 使用

```
CuaDB > insert 1 ann a@b.c
CuaDB > insert 2 bob b@x.c
CuaDB > select
1 | ann | a@b.c
2 | bob | b@x.c
CuaDB > .btree
CuaDB > .constant
CuaDB > .exit
```

- 数据按页（4096 字节）组织，退出时写回文件
- 元命令：`.exit` 退出、`.btree` 打印 B+ 树、`.constant` 打印页布局常量

## 分支说明

| 分支 | 内容 | 状态 |
|---|---|---|
| `main` | 列表存储版（整表按行数组保存，无节点结构） | 可编译可运行，作为基线 |
| `feature/btree` | 迁移到 B+ 树（新增 `include/Node.hpp`） | 开发中：插入/分裂/查找/跨页遍历/结构打印均通过验收，待补齐测试记录并合并 |

## 进度

> `- [x]` 已完成 · `- [ ]` 待完成 · 带 🚧 的是当前阶段

### 阶段 0 · B+ 树（🚧 代码在 `feature/btree`）

- [x] 叶子节点：初始化、有序插入、二分查找、打印
- [x] 叶子分裂（`leaf_node_split_and_insert`）
- [x] 内部节点访问器（子页、分界键、键数、最右子、父指针）
- [x] `create_new_root` 根分裂
- [x] 递归查找：`find` 循环下降，支持任意层
- [x] 迭代器跨页：`begin` / `end` 下潜到最左 / 最右叶子，`operator++` 跳页
- [x] 父节点更新（非根分裂）：修正旧页分界键 + 登记新页（必要时降级 right_child）
- [x] 内部节点分裂：按 LEFT/RIGHT 拆分，递归向上至根
- [x] `.btree` 先序打印整棵树（内部节点打 key 范围，叶子打范围 + 逐条 cell）
- [x] Release 构建冒烟（`-O3`、`NDEBUG`）
- [x] 验收：内部节点容量改为 3，插 200 行不崩、多层树 `select` 正确
- [x] 页结构检查工具（`tool/read_db`）与 CMake 接入
- [x] 测试用例清单（`测试日志.md`，T01–T34）
- [ ] 按测试清单完成测试并填写结果
- [ ] 合并回 main 并打 `v0.3.0`

### 阶段 1 · 页格式与记录编码

- [ ] 100 字节文件头（魔数、页大小、页数、freelist、schema cookie）
- [ ] 页类型与页头字段、槽目录（cell 指针数组）
- [ ] 记录编码：varint + serial type
- [ ] payload 局部分数与溢出页链
- [ ] 空闲块链与整理
- [ ] 跨页遍历改游标路径栈

### 阶段 2 · 缓冲区与删除

- [ ] 帧池、LRU 淘汰、脏页写回、页钉住
- [ ] 无缓存直通模式（用于性能对比）
- [ ] 删除：删 cell → 兄弟借用 → 节点合并 → 根塌陷
- [ ] freelist 页回收
- [ ] 范围查询

### 阶段 3 · SQL 前端

- [x] `insert` / `select` 基本语句（按空格切分）
- [ ] 词法分析
- [ ] LL(1) 递归下降语法分析，生成抽象语法树
- [ ] 表达式求值与三值逻辑
- [ ] WHERE 比较运算、等值条件自动选择 B+ 树索引
- [ ] 结果格式化输出、语法错误定位

### 阶段 4 · 系统目录与多表

- [ ] 目录表（自举）、schema 存储
- [ ] `CREATE TABLE` / `SHOW TABLES` / `SHOW INDEX`
- [ ] 约束：主键唯一、NOT NULL、VARCHAR 长度、类型检查
- [ ] 元组类型替换定长行结构

### 阶段 5 · Lua 扩展引擎

- [ ] 求值上下文重构（行为不变）
- [ ] 嵌入 Lua 运行时、函数注册表、`.load` / `.funcs`
- [ ] 查询条件中的脚本调用
- [ ] 值封送（整数精度、UTF-8 长度、NULL 映射）
- [ ] 能力分级与安全沙箱（禁用命令执行、写文件、debug 等）
- [ ] 指令预算与超时
- [ ] 聚合函数、自定义排序规则

### 阶段 6 · 测试与可视化

- [ ] `SHOW INDEX` 树形打印（页数、深度、填充率）
- [ ] 功能测试用例（等价类、边界值、异常输入）
- [ ] 性能实验：有无索引、有无缓冲区、脚本函数与内建函数

## 已知问题

1. `main` 上仍是列表存储版，B+ 树代码在 `feature/btree`
2. 列表中最多 `TABLE_MAX_ROWS`（100 × 13 = 1300）行，超出后页号越界无检查，会写坏内存
3. `feature/btree` 上页缓存无淘汰，百万行约 143k 页全常驻内存（约 581 MB）；`TABLE_MAX_PAGE` 现为 200000，约 140 万行后越界
4. `feature/btree` 的 `.btree` 输出无深度/行数上限，大库会产生上万行输出
5. `.btree` 之外的元命令用整行原文精确匹配，首尾带空格时无法识别
6. `insert` 按空格切分，用户名不能含空格；输入超长时未做长度检查

## 开发约定

- 提交信息前缀：`feat:` / `fix:` / `docs:` / `chore:`
- 功能开发在 `feature/` 分支，通过验收后合并回 `main`
- `main` 分支始终保持可编译
- 每次改动前 `git status` 确认工作区干净；测试库一律新建（页格式变更后旧库即作废）
