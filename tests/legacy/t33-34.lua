-- tests/t33-34.lua
-- T33 10 万条插入耗时 / T34 10 万条 select 耗时（只记录 + 宽松上限）
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t33-34/"
local image = ""
local N = 100000
local INSERT_LIMIT = 60      -- 秒
local SELECT_LIMIT = 10      -- 秒

local function mark(ok, detail, name)
    image = image .. (ok and "#" or "!")
    print(string.format("%s %s  %s", ok and "PASS" or "FAIL", name, detail or ""))
    return ok and 1 or 0
end

local db = head .. "t33.db"
lib.Rm(db, head .. "t33.sql", head .. "t33.out", head .. "t33.select")

-- T33 插入
lib.WriteAll(head .. "t33.sql", lib.SqlOf(lib.GteInsertContent(N, "rnd")))
local t0 = os.time()
local out, code = lib.Exec(db, head .. "t33.sql", head .. "t33.out")
local ins_cost = os.time() - t0

local size = 0
local f = io.open(db, "rb")
if f then size = f:seek("end"); f:close() end
local pages = math.floor(size / 4096)

local success = 0
do
    local succ = lib.Count(out, "SUCCESS")
    local ok = (code == 0) and (succ == N) and (ins_cost <= INSERT_LIMIT)
    success = success + mark(ok, ("%d 条 / %d s / %.1f MB / %d 页")
        :format(succ, ins_cost, size / 1048576, pages), "T33 10 万条插入")
end

-- T34 查询
lib.WriteAll(head .. "t33.sql", "select\n.exit\n")
local t1 = os.time()
local sel, code2 = lib.Exec(db, head .. "t33.sql", head .. "t33.select")
local sel_cost = os.time() - t1

do
    local ids = lib.ParseIds(sel)
    local ok = (code2 == 0) and (#ids == N) and (sel_cost <= SELECT_LIMIT)
    success = success + mark(ok, ("%d 行 / %d s"):format(#ids, sel_cost), "T34 10 万条查询")
end

local expect = 2
if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end
print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
