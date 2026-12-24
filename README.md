# 当前分支：feature/pagefmt

## 状态：进行中（目标 `v0.4.0`）

从 `main` 的 `v0.3.0` 切出。本分支把页格式从「项目自定义的定长页」换成 **SQLite 标准格式**。

## 现状与目标

| | `v0.3.0`（现状） | `v0.4.0`（目标） |
|---|---|---|
| 文件头 | 无 | 100 字节（魔数、页大小、页数、freelist、schema cookie…） |
| 页头 | 通用 6 / 叶子 10 / 内部 14 字节 | 8 / 12 字节，页类型 13（叶子）/ 5（内部） |
| 页内布局 | 定长 cell（297 字节），无槽目录 | 槽目录（2 字节指针）+ 变长 cell |
| 记录编码 | 定长 293 字节（id 4 + 用户名 33 + 邮箱 256） | varint + serial type，变长 |
| 大记录 | 不支持 | payload 局部分数 + overflow 链 |
| 空闲空间 | 不回收 | freeblock 链 + 碎片阈值 60 + 整理 |
| 跨页 | 页头 `parent` 指针 + `next_leaf_page` | 游标（`Cursor`）路径栈 |

## 已完成

- 从 `main@v0.3.0` 切出，继承 B+ 树的插入 / 分裂 / 查找 / 跨页遍历 / 结构打印
- 继承 `tool/read_db`（目前解析自定义格式，第 1.9 步改为解析新格式）
- 继承 `tests/`（T01–T34，8 组自动化）

## 待办

- [ ] 100 字节文件头（魔数、页大小、页数、freelist、schema cookie、文本编码）
- [ ] 页类型 13 / 5，页头 8 / 12 字节（内部页多最右孩子指针）
- [ ] 槽目录（2 字节 cell 指针），cell 不存自身长度
- [ ] cell 格式：叶子存 payload 长度 + rowid，内部存左孩子 + rowid
- [ ] 记录编码：varint + serial type
- [ ] payload 局部分数公式与 overflow 链
- [ ] freeblock 链 + 碎片阈值 60 + 整理
- [ ] 去掉 `is_root` / `parent`，跨页遍历改游标路径栈
- [ ] `read_db` 改解析新格式，测试日志补阶段 1 用例

## 验收结果

与真实 `sqlite3` 库逐字段 hexdump 对照通过；1 000 行 + 3 000 字节长行双向可读；T01–T34 回归通过。

| 项 | 结果 |
|---|---|
| 文件头对照 | 待测 |
| 页头与页类型对照 | 待测 |
| 槽目录对照 | 待测 |
| 记录编码对照 | 待测 |
| 长行（3 000 字节）双向可读 | 待测 |
| 本项目的库由 `sqlite3` 读取 | 待测 |
| `sqlite3` 的库由本项目读取 | 待测 |
| T01–T34 回归 | 待测 |

## 已知限制（继承自 `v0.3.0`）

- 页缓存无淘汰：访问过的页全部常驻内存，百万行约 143k 页 / 581 MB；`TABLE_MAX_PAGE` 为 200000
- 无删除、无事务、无并发；写盘发生在析构阶段，异常终止会丢数据
- 叶子分裂固定 7/7，顺序插入时页利用率约 54%
- 字段定长（用户名 32、邮箱 256），超长静默截断；`insert` 按空格切分，字段不能含空格
- 空库执行 `.btree` 触发断言（`get_max_key: leaf node is empty`）
- 元命令区分尾随空格
- **不变量**：内部节点 `cell[i].key` 必须等于 `child[i]` 子树最大 rowid，分裂时必须维护

## 下一分支

`feature/buffer`：缓冲区与删除（`v0.5–v0.6`）

- 帧池 + LRU 淘汰 + 脏页写回 + 页钉住
- 无缓存直通模式（用于“开关缓冲区”对比）
- 删除：兄弟借用 → 节点合并 → 根塌陷
- freelist（trunk / leaf 两级）页回收
- 范围查询（游标 seek + next）

## 合并到 main

1. `git push origin feature/pagefmt`
2. `git checkout main && git pull`
3. `git merge feature/pagefmt`
4. `README.md` 冲突属正常现象，保留 main 的版本：
   `git checkout --ours README.md && git add README.md && git commit`
5. 在 main 上重新构建并跑 `cd tests && lua run_all.lua`，确认合并没丢改动
6. `git push origin main`
7. `git tag -a v0.4.0 -m "页格式换成 SQLite 标准：hexdump 对照与双向可读通过"` 然后 `git push origin v0.4.0`
8. `git checkout -b feature/buffer`
