-- tests/t25-27.lua
-- T25 .btree / T26 .constant / T27 元命令带尾随空格（XFAIL：期望仍失败）
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t25-27/"
local image = ""

local function mark(ok, detail, name)
    image = image .. (ok and "#" or "!")
    print(string.format("%s %s  %s", ok and "PASS" or "FAIL", name, detail or ""))
    return ok and 1 or 0
end

local db = head .. "t25.db"
lib.Rm(db, head .. "t25.sql", head .. "t25.out")

-- 建一个 200 行的库（100 行就够触发内部节点，用 200 保持一致）
lib.WriteAll(head .. "t25.sql", lib.SqlOf(lib.GteInsertContent(200, "asc")))
lib.Exec(db, head .. "t25.sql", head .. "t25.out")

local success = 0

-- T25 .btree 输出结构
do
    lib.WriteAll(head .. "t25.sql", ".btree\n.exit\n")
    local bt = lib.Exec(db, head .. "t25.sql", head .. "t25.btree")
    local nodes = lib.ParseBTree(bt)
    local internal, leaves, cells = 0, 0, 0
    for _, nd in ipairs(nodes) do
        if nd.kind == "internal" then internal = internal + 1
        else leaves = leaves + 1; cells = cells + nd.cells end
    end
    local ok = (#nodes > 0) and (internal >= 1) and (cells == 200)
    success = success + mark(ok, ("节点 %d（内部 %d，叶子 %d），cell %d"):format(#nodes, internal, leaves, cells), "T25 .btree 输出")
end

-- T26 .constant 输出
do
    lib.WriteAll(head .. "t25.sql", ".constant\n.exit\n")
    local cst = lib.Exec(db, head .. "t25.sql", head .. "t25.constant")
    local has_cells = cst:find("LEAF_NODE_MAX_CELLS", 1, true) ~= nil
    local has_row   = cst:find("ROW SIZE", 1, true) ~= nil
    local ok = (#cst > 0) and has_cells and has_row
    success = success + mark(ok, ("%d 字节，含常量 %s"):format(#cst, tostring(has_cells and has_row)), "T26 .constant 输出")
end

-- T27 尾随空格的元命令：现状是 UNRECOGNIZED（已知限制，期望仍失败）
do
    lib.WriteAll(head .. "t25.sql", ".btree \n.exit\n")
    local out = lib.Exec(db, head .. "t25.sql", head .. "t25.space")
    local unrecognized = out:find("Unrecognized", 1, true) ~= nil
                    or out:find("unrecognized", 1, true) ~= nil
    -- XFAIL：如果它仍然不识别，算“符合预期”；如果突然能识别了，说明行为变了，需要人看
    success = success + mark(unrecognized, unrecognized and "仍是 UNRECOGNIZED（已知限制）" or "已能识别（行为变化，请确认）", "T27 元命令带空格(XFAIL)")
end

local expect = 3
if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end
print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
