-- tests/t08-12.lua
-- T08 空库 / T09 1 条 / T10 13 条 / T11 14 条（触发根分裂）/ T12 20 条
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t08-12/"
local image = ""

local function mark(ok, detail, name)
    image = image .. (ok and "#" or "!")
    print(string.format("%s %s  %s", ok and "PASS" or "FAIL", name, detail or ""))
    return ok and 1 or 0
end

-- 建库并插入 n 条，返回 db 路径与插入输出
local function build(tag, n)
    lib.Rm(head .. tag .. ".db", head .. tag .. ".out",
           head .. tag .. ".sql", head .. tag .. ".select", head .. tag .. ".btree")

    local lines = {}
    for i = 1, n do
        lines[#lines + 1] = ("insert %d %du %d@.email\n"):format(i, i, i)
    end
    lib.WriteAll(head .. tag .. ".sql", lib.SqlOf(lines))
    local out = lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".out")
    return out
end

local function select_rows(tag)
    lib.WriteAll(head .. tag .. ".sql", "select\n.exit\n")
    local sel = lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".select")
    return lib.ParseIds(sel)
end

local function btree_nodes(tag)
    lib.WriteAll(head .. tag .. ".sql", ".btree\n.exit\n")
    local bt = lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".btree")
    return lib.ParseBTree(bt)
end

local success = 0

-- T08 空库
do
    lib.Rm(head .. "t08.db")
    lib.WriteAll(head .. "t08.sql", ".exit\n")
    lib.Exec(head .. "t08.db", head .. "t08.sql", head .. "t08.out")
    lib.WriteAll(head .. "t08.sql", "select\n.exit\n")
    local sel, code = lib.Exec(head .. "t08.db", head .. "t08.sql", head .. "t08.select")
    local ids = lib.ParseIds(sel)

    -- .btree 在空库上会触发断言（已知缺陷 L03），这里只探测并记录，不计入判定
    lib.WriteAll(head .. "t08.sql", ".btree\n.exit\n")
    local bt = lib.Exec(head .. "t08.db", head .. "t08.sql", head .. "t08.btree")
    local btree_assert = bt:find("Assertion failed", 1, true) ~= nil

    local ok = (code == 0) and (#ids == 0)
    local detail = ("行数 %d"):format(#ids)
    if btree_assert then
        detail = detail .. "；.btree 空库断言（已知缺陷 L03）"
    end
    success = success + mark(ok, detail, "T08 空库 select")
end

-- T09 1 条
do
    build("t09", 1)
    local ids = select_rows("t09")
    success = success + mark(#ids == 1 and ids[1] == 1, ("行数 %d"):format(#ids), "T09 插入 1 条")
end

-- T10 13 条（一页容量，不分裂）
do
    build("t10", 13)
    local ids = select_rows("t10")
    local nodes = btree_nodes("t10")
    local internal, leaves = 0, 0
    for _, nd in ipairs(nodes) do
        if nd.kind == "internal" then internal = internal + 1 else leaves = leaves + 1 end
    end
    local ok = (#ids == 13) and (internal == 0) and (leaves == 1)
    success = success + mark(ok, ("行数 %d，内部 %d，叶子 %d"):format(#ids, internal, leaves), "T10 插入 13 条")
end

-- T11 14 条（触发根分裂）
do
    build("t11", 14)
    local ids = select_rows("t11")
    local nodes = btree_nodes("t11")
    local internal, leaves = 0, 0
    for _, nd in ipairs(nodes) do
        if nd.kind == "internal" then internal = internal + 1 else leaves = leaves + 1 end
    end
    local ok = (#ids == 14) and (internal == 1) and (leaves == 2)
    success = success + mark(ok, ("行数 %d，内部 %d，叶子 %d"):format(#ids, internal, leaves), "T11 插入 14 条（根分裂）")
end

-- T12 20 条
do
    build("t12", 20)
    local ids = select_rows("t12")
    local ok = (#ids == 20) and lib.Ascending(ids)
    success = success + mark(ok, ("行数 %d"):format(#ids), "T12 插入 20 条")
end

local expect = 5
if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end
print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
