# CuaDB

用 C++ 从零实现的小型关系型数据库。目标链路：页缓存 → B+ 树 → SQL 前端 → Lua 扩展，
最终支持在查询条件中调用 Lua 脚本，使过滤条件可以引用外部资源的结果。

## 目录结构

```
include/        头文件：页布局与节点、表与迭代器、SQL 语句、元命令
src/main.cpp    程序入口与 REPL
tool/           落盘结构检查工具（read_db）
tests/          测试脚本（Lua）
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
| `feature/btree` | 迁移到 B+ 树（新增 `include/Node.hpp`） | 已完成（`v0.3.0`）：插入/分裂/查找/跨页遍历/结构打印/自动化测试全部通过 |

## 进度

> `- [x]` 已完成 · `- [ ]` 待完成 · 带 🚧 的是当前阶段
> 阶段顺序：B+ 树 → 页格式 → 缓冲区与删除 → SQL 前端 → 目录与多表 → Lua 扩展 → 测试与实验

### 阶段 0 · B+ 树（✅ 已完成，已合并，`v0.3.0`）

- [x] 叶子节点：初始化、有序插入、二分查找、打印
- [x] 叶子分裂（`leaf_node_split_and_insert`）
- [x] 内部节点访问器（子页、分界键、键数、最右子、父指针）
- [x] `create_new_root` 根分裂
- [x] 递归查找：`find` 循环下降，支持任意层
- [x] 迭代器跨页：`begin` / `end` 下潜到最左 / 最右叶子，`operator++` 跳页
- [x] 父节点更新（非根分裂）：修正旧页分界键 + 登记新页（必要时降级 right_child）
- [x] 内部节点分裂：按 LEFT/RIGHT 拆分，递归向上至根
- [x] `.btree` 先序打印整棵树（内部节点打 key 范围，叶子打范围 + 逐条 cell）
- [x] 页结构检查工具（`tool/read_db`）与 CMake 接入
- [x] 测试用例清单（`测试日志.md`，T01–T34）
- [x] 小扇出验收（容量改 3）与 Release 冒烟
- [x] 按测试清单完成测试并填写结果（T01–T34，8/8 组自动化通过）
- [x] 合并回 `main` 并打 `v0.3.0`

验收：插 10 万行 0 失败、`select` 行数与顺序正确、叶子 key 范围连续、可达页数 = 总页数。

### 阶段 1 · 页格式换成 SQLite 标准（🚧 进行中，分支 `feature/pagefmt`，目标 `v0.4.0`）

- [ ] 文件头（100 字节）：魔数、页大小、读写版本、reserved、payload 分数、页数、freelist 首页与页数、schema cookie、schema 格式号、缓存大小、最大根页、文本编码、用户版本、应用 ID、版本有效号
  - 验收：与 `sqlite3` 空库前 100 字节逐字节一致
- [ ] 页头与页类型：13（表叶子）/ 5（表内部），页头 8 / 12 字节（内部页多一个最右孩子指针）
  - 验收：读 `sqlite3` 库，页头各字段与 `hexdump` 对照
- [ ] 槽目录：页头之后的 2 字节 cell 指针数组，按 rowid 升序；cell 内容从页尾向前生长
  - 验收：cell 数、指针顺序、cell 内容起点与 `sqlite3` 一致
- [ ] cell 格式：叶子 = payload 长度 varint + rowid varint + payload（+ 溢出页号 4 字节）；内部 = 左孩子 4 字节 + rowid varint
  - 验收：不溢出的短记录与溢出的长记录，各与 `sqlite3` 逐字节对照
- [ ] 记录编码：varint（1~9 字节，7 位/字节）+ serial type（0=NULL、1~6=整数、7=浮点、8=0、9=1、≥12 偶数=blob / 奇数=text）
  - 验收：各类型写入后用 `typeof` / `quote` 核对取值
- [ ] payload 局部分数与 overflow 链：`maxLocal = usable-35`、`minLocal = (usable-12)*32/255-23`，链尾页号填 0
  - 验收：3 000 字节长行，`sqlite3` 可读本项目的库，本项目也可读 sqlite3 的长行
- [ ] freeblock 链与整理：块首地址 + 长度、相邻块合并、碎片阈值 60 字节后 `defragment`
  - 验收：反复删插后页内无碎片残留，`sqlite3` 打开无异常
- [ ] 去掉页头 `is_root` / `parent`，跨页遍历改为游标路径栈（`Cursor` 保存根到叶的页号与 cell 下标）
  - 验收：`find`、迭代器、`next_leaf_page` 改为基于游标后，T01–T04、T13–T17 通过
- [ ] 工具与测试更新：`tool/read_db` 解析新格式、新增与本机 `sqlite3` 的 hexdump 对照脚本、测试日志补阶段 1 用例
  - 验收：原有 T01–T34 全量回归通过

验收：与真实 `sqlite3` 库逐字段 hexdump 对照通过；1 000 行随机插入 + 3 000 字节长行双向可读；原有 T01–T34 全部通过。

### 阶段 2 · 缓冲区与删除（`v0.5–v0.6`）

- [ ] 帧池 + LRU 淘汰 + 脏页写回 + 页钉住
- [ ] 无缓存直通模式（用于“开关缓冲区”对比）
- [ ] 删除：兄弟借用 → 节点合并 → 根塌陷
- [ ] freelist（trunk / leaf 两级）页回收
- [ ] 范围查询（游标 seek + next）

验收：十万行随机删 1 万后结构校验通过、键序正确、反复删插页数稳定。

### 阶段 3 · SQL 前端（`v0.7.0`）

- [x] `insert` / `select` 基本语句（按空格切分，后续替换）
- [ ] 词法分析（关键字、标识符、数字、字符串、注释）
- [ ] LL(1) 递归下降语法分析 + AST（CREATE / INSERT / SELECT / DELETE / SHOW）
- [ ] 表达式求值与三值逻辑
- [ ] WHERE 五种比较 + 等值条件自动走 B+ 树索引
- [ ] 结果表格化输出、语法错误带位置信息

验收：SQL 用例矩阵通过；索引路径与全表扫描结果一致。

### 阶段 4 · 目录与多表（`v0.8.0`）

- [ ] `cuadb_master` 目录表自举、schema blob、`CREATE TABLE`
- [ ] `Value` / `Tuple` 替换定长 `Row`，schema 驱动编解码
- [ ] 约束：主键唯一、NOT NULL、VARCHAR 长度、类型检查
- [ ] `SHOW TABLES` / `SHOW INDEX`

### 阶段 5 · Lua 扩展引擎（`v1.0.0`）

- [ ] M0 求值上下文打包（行为不变）
- [ ] M1 嵌入 Lua 5.4 + 函数注册表 + `.load` / `.funcs`
- [ ] M1 `WHERE lua('func', col)` 谓词与取值两种用法 + 值封送
- [ ] M2 能力分级 SAFE / EXTERNAL / UNSAFE + 沙箱 + 指令预算
- [ ] M3 聚合函数（自定义排序规则视进度裁剪）

### 阶段 6 · 测试、实验与论文

- [ ] `SHOW INDEX` 树形打印 + 页数 / 深度 / 填充率
- [ ] 功能测试用例集（等价类、边界值、异常注入）
- [ ] 性能实验：有无索引、有无缓冲区、脚本函数与内建函数
- [ ] 论文按“系统分析”口径撰写，实现语言写 C++20

## 已知问题

1. 当前数据库表只能存取固定长度字段数据
2. 列表中最多 `TABLE_MAX_ROWS`（100 × 13 = 1300）行，超出后页号越界无检查，会写坏内存
3. `feature/btree` 上页缓存无淘汰，百万行约 143k 页全常驻内存（约 581 MB）；`TABLE_MAX_PAGE` 现为 200000，约 140 万行后越界
4. `feature/btree` 的 `.btree` 输出无深度/行数上限，大库会产生上万行输出；空库执行 `.btree` 会触发断言
5. `.btree` 之外的元命令用整行原文精确匹配，首尾带空格时无法识别
6. `insert` 按空格切分，用户名不能含空格；输入超长时未做长度检查

## 开发约定

- 提交信息前缀：`feat:` / `fix:` / `docs:` / `chore:`
- 功能开发在 `feature/` 分支，通过验收后合并回 `main`
- `main` 分支始终保持可编译
- 每次改动前 `git status` 确认工作区干净；测试库一律新建（页格式变更后旧库即作废）
