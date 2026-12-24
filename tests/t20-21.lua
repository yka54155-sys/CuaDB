-- tests/t20-21.lua
-- T20 重新打开后 select 正确 / T21 重新打开后 .btree 与首次一致
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t20-21/"
local image = ""

local function mark(ok, detail, name)
    image = image .. (ok and "#" or "!")
    print(string.format("%s %s  %s", ok and "PASS" or "FAIL", name, detail or ""))
    return ok and 1 or 0
end

lib.Rm(head .. "t20.db", head .. "t20.sql", head .. "t20.out",
       head .. "t20.select1", head .. "t20.select2",
       head .. "t20.btree1", head .. "t20.btree2")

-- 第一次：插入 + select + .btree
lib.WriteAll(head .. "t20.sql", lib.SqlOf(lib.GteInsertContent(200, "rnd")))
local ins = lib.Exec(head .. "t20.db", head .. "t20.sql", head .. "t20.out")

lib.WriteAll(head .. "t20.sql", "select\n.exit\n")
lib.Exec(head .. "t20.db", head .. "t20.sql", head .. "t20.select1")

lib.WriteAll(head .. "t20.sql", ".btree\n.exit\n")
lib.Exec(head .. "t20.db", head .. "t20.sql", head .. "t20.btree1")

-- 第二次：重新打开同一个库（新的进程）
lib.WriteAll(head .. "t20.sql", "select\n.exit\n")
local _, code = lib.Exec(head .. "t20.db", head .. "t20.sql", head .. "t20.select2")

lib.WriteAll(head .. "t20.sql", ".btree\n.exit\n")
lib.Exec(head .. "t20.db", head .. "t20.sql", head .. "t20.btree2")

local s1 = lib.ReadAll(head .. "t20.select1")
local s2 = lib.ReadAll(head .. "t20.select2")
local b1 = lib.ReadAll(head .. "t20.btree1")
local b2 = lib.ReadAll(head .. "t20.btree2")

local ids = lib.ParseIds(s2)
local success = 0

-- T20 重开后 select 与首次一致，且数据正确
do
    local ok = (code == 0) and (s1 == s2) and (#ids == 200)
        and lib.Ascending(ids) and (not lib.HasDup(ids))
        and lib.Count(ins, "SUCCESS") == 200
    success = success + mark(ok, ("行数 %d，与首次一致 %s"):format(#ids, tostring(s1 == s2)), "T20 重开后 select")
end

-- T21 重开后 .btree 与首次一致
do
    local ok = (b1 ~= "") and (b1 == b2)
    local nodes = lib.ParseBTree(b2)
    success = success + mark(ok, ("节点 %d 个，结构一致 %s"):format(#nodes, tostring(b1 == b2)), "T21 重开后 .btree")
end

local expect = 2
if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end
print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
