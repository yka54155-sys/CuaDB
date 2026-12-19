# 当前分支：feature/btree

⚠️ 本分支正在把存储层从「列表版」迁移到「B+ 树」。**这里不是稳定版本**，稳定版在 `main`。

## 目标

把存储结构从「整表按行数组保存」改为「4KB 定长页 + B+ 树索引」：
内部节点访问器 → 根分裂 → 递归查找 → 迭代器跨页 → 父节点挂接 → 内部节点分裂 → 结构可视化。

## 已完成

**B+ 树主体**

- 内部节点访问器、`leaf_node_insert`、`internal_node_insert`（含"新孩子当最右 → 原 right_child 降级"）
- `Table::create_new_root()`：根分裂；根分裂发生在内部节点层时，同步修正被搬到新页的全部孩子的 parent
- `Table::find()`：循环下降，支持任意层内部节点（`idx == num_keys` 走 `right_child`）
- `Table::begin()` / `Table::end()`：分别下潜到最左 / 最右叶子
- `Table::next_leaf_page()`：靠父指针上溯、用分界键定位兄弟、再下潜到最左叶子
- `operator++`：页内前进 → 本叶末尾跳下一页 → 全表末尾把 `cell_num` 置为 `num_cells` 归位到 `end()`
- `get_max_key()`：叶子取最后一条 key，内部节点沿 `right_child` 递归到底
- `Table::update_parent_cell(old_page, new_page)`：非根分裂后
  先用页号在父节点里定位旧页、把分界键改成新最大键，再登记新页（必要时降级原 right_child）
- `Table::internal_node_split_and_insert()`：内部节点按 LEFT/RIGHT 拆分，
  维护新页孩子的 parent、把旧页最后一个孩子提升为 right_child、父节点满时向上递归

**结构可视化**

- `Table::btree_print()`：显式栈非递归**先序遍历**，弹出即打印；
  内部节点按 `right_child → child[n-1..0]` 倒序压栈，保证从左到右输出；叶子不压栈，栈空即结束
- `Table::internal_node_print()`：页号 + key 范围（`get_min_key` / `get_max_key`）
- `Table::leaf_node_print()`：页号 + key 范围 + 逐条 cell
- `.btree` 元命令改为调用 `btree_print`；叶子刻意多缩进一级，便于把 cell 明细与节点视觉分层

**工具与文档**

- `tool/read_db.cpp`：按页类型 dump 页头、cell、key 与行内容；已接入 CMake（`bin/read_db`）
- `测试日志.md`：环境表、判定公式、T01–T34 用例清单、缺陷登记表、未覆盖项、历史缺陷记录

## 验收结果

### 数据与结构（独立检查器 + `.btree` 双重核对）

| 插入方式 | 插入量 | 键不匹配 | 键序错 | 孤儿页 | `select` |
|---|---|---|---|---|---|
| 升序 / 降序 / 交错 / 随机 | 200 | 0 | 0 | 0 | 行数一致、严格递增 |
| 升序 / 降序 / 交错 / 随机 | 2 000 | 0 | 0 | 0 | 一致 |
| 随机 | 20 000 | 0 | 0 | 0 | 一致 |
| 升序 / 随机 | 100 000 | 0 | 0 | 0 | 100 000 行、递增 |

> 降序与随机插入会触发中间/左侧叶子分裂，是父节点分界键的主要验证路径；
> 升序插入只覆盖「right_child 降级」这一条分支。

### `.btree` 输出核对

| 检查项 | 结果 |
|---|---|
| 遍历顺序 | 先序、从左到右 |
| 缩进层级 | 2 万行：`0 / 2 / 6` 三段（叶子额外一级） |
| 内部节点范围 | 父范围 = 子范围并集，兄弟不重叠 |
| 叶子范围 | 连续递增，最后一项上界 = 最大 key |
| 数量互证 | 所有 leaf 的 cell 明细条数之和 = `select` 行数 |
| 页号唯一 | 每个页号只出现一次 |

### 构建与平台

| 项 | 结果 |
|---|---|
| Debug 构建 | 通过，0 warning |
| Release 构建（`-O3`、`NDEBUG`） | 通过，2 万行随机插入无崩溃、`select` 正确 |
| 小扇出（`INTERNAL_NODE_MAX_CELLS = 3`） | 200 行：失败 0、`select` 200、四层树、结构正确 |

## 待办

- [ ] 按 `测试日志.md` 的 T01–T34 逐项测试并填写结果
- [ ] 版本收尾：合并回 `main` 并打 `v0.3.0`

## 已知隐患

- **不变量**：内部节点 `cell[i].key` 必须精确等于 `child[i]` 子树的最大 rowid。
  插入本身不会破坏它（按"第一个 ≥ k"路由，能落入某孩子的键必然不超过它的分界键；
  只有最右孩子才会变大，而最右孩子不存键）。**分裂必须维护它**：旧页最大值变小要改键，
  新页要插入一条 `(新页最大键, 新页)` 的 cell。遗漏的后果不是崩溃而是静默错误：
  父节点出现重复键 → 查找路由到错误的子树 → `find` 返回非最右叶子的末尾位置（触发 `key()` 断言），
  或叶子键序被破坏导致 `select` 永远走不到 `end()`（死循环）。
- `find()` 未命中的"插入位置"与 `end()` 恰好相等，这个等式依赖**没有删除**。
  实现删除后 `num_cells` 位置会出现在非最右叶子，必须改用 `INVALID_PAGE_NUM` 作哨兵。
- `next_leaf_page()` 依赖页头的 `parent` 指针；删除后可能出现空叶子
  （`get_max_key` 会对空叶子断言），届时定位方式需与删除/合并一起重做。
- 页缓存无淘汰：`Pager` 把访问过的页全部常驻内存（`pages[TABLE_MAX_PAGE]`）。
  百万行实测约 143k 页 / 560 MB 文件 / 581 MB 峰值内存；`TABLE_MAX_PAGE` 现为 200000，
  按当前页密度约 140 万行后越界。
- 分裂固定 7/7（叶子），顺序插入时页利用率约 54%（约 7 行/页）。
- `.btree` 输出没有深度或行数上限，十万行库约有上万行输出，建议重定向到文件。
- `get_min_key()` 对空叶子会越界读取（空叶子没有 key），当前依赖“树中没有空叶子”这一前提。
- 测试库必须新建。复用旧库会把上一轮遗留的页当成这一轮的结果。

## 合并到 main 的步骤

1. 完成「待办」两项（测试日志填完）
2. `git push origin feature/btree`
3. `git checkout main && git pull`
4. `git merge feature/btree`
5. 遇到 `CONFLICT (add/add): README.md` 属正常现象，保留 main 的版本：
   `git checkout --ours README.md && git add README.md && git commit`
6. 在 main 上重新构建并跑一次冒烟（200 条 + 2 万条 + `.btree`），确认合并没丢改动
7. `git push`
8. `git tag -a v0.3.0 -m "B+ 树：插入/分裂/查找/跨页遍历/结构打印通过验收"` 然后 `git push origin v0.3.0`
9. 从 main 拉出下一分支：`git checkout -b feature/pagefmt`
