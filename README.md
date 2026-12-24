# 当前分支：feature/btree

## 状态：已完成（`v0.3.0`）

把存储层从「整表按行数组保存」改为「4KB 定长页 + B+ 树索引」，并补齐结构打印、检查工具与自动化测试。
下一阶段（页格式换成 SQLite 标准）在 `feature/pagefmt`。

## 已完成

**B+ 树主体**

- 内部节点访问器、`leaf_node_insert`、`internal_node_insert`（含“新孩子当最右 → 原 right_child 降级”）
- `Table::create_new_root()`：根分裂；根分裂发生在内部节点层时，同步修正被搬到新页的全部孩子的 parent
- `Table::find()`：循环下降，支持任意层内部节点（`idx == num_keys` 走 `right_child`）
- `Table::begin()` / `Table::end()`：分别下潜到最左 / 最右叶子
- `Table::next_leaf_page()`：靠父指针上溯、用分界键定位兄弟、再下潜到最左叶子
- `operator++`：页内前进 → 本叶末尾跳下一页 → 全表末尾归位到 `end()`
- `get_max_key()` / `get_min_key()`：叶子取端点 key，内部节点沿 `right_child` / `child[0]` 递归到底
- `Table::update_parent_cell(old_page, new_page)`：非根分裂后
  先用页号在父节点里定位旧页、把分界键改成新最大键，再登记新页（必要时降级原 right_child）
- `Table::internal_node_split_and_insert()`：内部节点按 LEFT/RIGHT 拆分，
  维护新页孩子的 parent、把旧页最后一个孩子提升为 right_child、父节点满时向上递归

**结构可视化**

- `Table::btree_print()`：显式栈非递归**先序遍历**；内部节点按 `right_child → child[n-1..0]` 倒序压栈，
  保证从左到右输出；叶子不压栈，栈空即结束
- `Table::internal_node_print()`：页号 + key 范围
- `Table::leaf_node_print()`：页号 + key 范围 + 逐条 cell；叶子刻意多缩进一级
- `.btree` 元命令调用上述实现

**工具与测试**

- `tool/read_db.cpp`：按页类型 dump 页头、cell、key 与行内容，接入 CMake
- `tests/`：Lua 测试框架（`run_all.lua` + 8 个分组文件 + `lua_lib/lib.lua`），
  跨 Windows / Linux，期望文件比较与结构不变量断言并用
- `测试日志.md`：环境、判定公式、T01–T34 结果、缺陷登记、未覆盖项

## 验收结果

### 自动化（`cd tests && lua run_all.lua`，两平台均 8/8 组通过）

| 组 | 用例 | 结果 |
|---|---|---|
| T01–T04 | 升序 / 降序 / 交错 / 随机，各 200 条 | 4/4 通过，`select` 输出与期望逐字节一致 |
| T05–T07 | 2 000 / 20 000 / 100 000 条随机 | 3/3 通过，行数、递增、无重复、首尾正确 |
| T08–T12 | 空库 / 1 / 13 / 14（根分裂）/ 20 条 | 5/5 通过；13 条 1 叶子，14 条 1 内部 + 2 叶子 |
| T13–T17 | `.btree` 结构不变量 | 5/5 通过：cell 合计 = 行数、叶子范围连续、范围自洽、内部范围层叠、页号唯一 |
| T20–T21 | 重开后 `select` / `.btree` | 2/2 通过，与首次逐字节一致 |
| T25–T27 | `.btree` / `.constant` / 元命令带空格 | 3/3 通过（第三项为 XFAIL，仍是 UNRECOGNIZED） |
| T28–T32 | 重复主键 / 超长 / 含空格 / 空字段 / 未知 SQL | 5/5 通过，均不崩溃 |
| T33–T34 | 10 万条插入 / 查询 | 2/2 通过：约 1 s、库 42.6 MB（10 896 页）、查询 < 1 s |

### 手工（需改常量重编译或切构建配置）

| 项 | 结果 |
|---|---|
| T18–T19 小扇出（`INTERNAL_NODE_MAX_CELLS = 3`） | 200 条 0 失败，四层树（13 internal + 28 leaf），改回 510 后复跑通过 |
| T22 Debug 构建 | 通过，0 error / 0 warning |
| T23 Release 构建冒烟 | 通过，`-O3` + `NDEBUG` 下 2 万条随机插入无崩溃 |
| T24 Linux 构建 | 通过，全量测试在同一平台跑通 |

### 规模数据

| 行数 | 叶子数 | 内部节点 | 库大小 |
|---|---|---|---|
| 2 000 | 217 | 1 | 864 KB |
| 20 000 | 2 164 | 9 | 8 692 KB |
| 100 000 | 10 896 页合计 | — | 43 584 KB |

## 已知限制

- 超长字段（username > 32、email > 256 字节）被静默截断，无长度校验
- 字段不能含空格：`insert` 按空格切分，含空格会字段错位
- 空库执行 `.btree` 触发断言（`get_max_key: leaf node is empty`），Debug 下 abort
- 元命令区分尾随空格，`.btree ` 返回 UNRECOGNIZED
- 页缓存无淘汰：访问过的页全部常驻内存，百万行约 143k 页 / 581 MB；`TABLE_MAX_PAGE` 为 200000，约 140 万行后越界
- 叶子分裂固定 7/7，顺序插入时页利用率约 54%
- 写盘发生在析构阶段，异常终止（SIGINT/SIGPIPE/崩溃）会丢数据
- `.btree` 输出无深度/行数上限，大库会产生上万行输出
- **不变量**：内部节点 `cell[i].key` 必须等于 `child[i]` 子树最大 rowid；分裂时必须维护它，
  否则表现为父节点重复键 → 路由错误 → `find` 返回非法位置或 `select` 死循环（不是崩溃，是静默错误）

## 下一分支

`feature/pagefmt`：页格式换成 SQLite 标准

- 100 字节文件头（魔数、页大小、页数、freelist、schema cookie）
- 页类型 13 / 5，页头 8 / 12 字节，槽目录（2 字节 cell 指针）
- serial type + varint、payload 局部分数公式、overflow 链
- freeblock 链 + 碎片阈值 + 整理
- 去掉 `is_root` / `parent`，跨页遍历改游标路径栈

验收：与真实 `sqlite3` 库逐字段 hexdump 对照通过；1 000 行与 3 000 字节长行正确。

## 合并到 main

1. `git push origin feature/btree`
2. `git checkout main && git pull`
3. `git merge feature/btree`
4. `README.md` 冲突属正常现象，保留 main 的版本：
   `git checkout --ours README.md && git add README.md && git commit`
5. 在 main 上重新构建并跑 `cd tests && lua run_all.lua`，确认合并没丢改动
6. `git push origin main`
7. `git tag -a v0.3.0 -m "B+ 树：插入/分裂/查找/跨页遍历/结构打印通过验收"` 然后 `git push origin v0.3.0`
8. `git checkout -b feature/pagefmt`
