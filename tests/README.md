# tests —— CuaDB 自动化测试

## 运行

```bash
# 从仓库根构建
cmake -S . -B build && cmake --build build -j8

# 全量（在 tests/ 目录下）
cd tests && lua run_all.lua

# 单组
lua t01-04.lua
lua t13-17.lua
```

Lua 5.2 及以上即可，无第三方库。Windows / Linux 通用（路径与 `mkdir` 由 `lua_lib/lib.lua` 处理）。

产物写入 `tests/out/<组>/`，已被 `.gitignore` 忽略；每次运行覆盖。

## 文件

| 文件 | 用例 | 说明 |
|---|---|---|
| `run_all.lua` | — | 依次运行下列各组，汇总通过数 |
| `t01-04.lua` | T01–T04 | 升序 / 降序 / 交错 / 随机各 200 条 |
| `t05-07.lua` | T05–T07 | 2 000 / 20 000 / 100 000 条随机 |
| `t08-12.lua` | T08–T12 | 空库、1 条、13 条、14 条（根分裂）、20 条 |
| `t13-17.lua` | T13–T17 | `.btree` 结构不变量（cell 总数、范围连续、范围自洽、内部覆盖、页号唯一） |
| `t20-21.lua` | T20–T21 | 持久化：重开后 `select` 与 `.btree` 与首次一致 |
| `t25-27.lua` | T25–T27 | `.btree`、`.constant`、元命令带尾随空格（XFAIL） |
| `t28-32.lua` | T28–T32 | 重复主键、超长字段、含空格、空字段、未知 SQL |
| `t33-34.lua` | T33–T34 | 10 万条插入 / 查询耗时与体积 |
| `lua_lib/lib.lua` | — | 路径、执行、统计、`.btree` 解析、测试数据生成 |

## 手工项

以下用例需要改常量重编译或切换构建配置，未纳入 `run_all.lua`：

- **T18–T19**：把 `INTERNAL_NODE_MAX_CELLS` 改为 3 重编译，插 200 条验证多层树；测完必须改回
- **T22–T24**：Debug / Release 构建冒烟、Linux 编译

## 约定

- 每个组文件返回 `1`（全通过）或 `0`（有失败），供 `run_all.lua` 汇总
- 判定只用两类：**期望文件逐字节比较**（输出稳定）与**结构不变量断言**（`select` 结果、`.btree` 结构）
- 不稳定的量（页号、叶子数量、库文件大小）只记录，不作为通过条件
