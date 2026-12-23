-- tests/t05-07.lua
-- T05 随机 2000 / T06 随机 20000 / T07 随机 100000
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t05-07/"
local image = ""

local function scale_case(tag, n, order)
    lib.Rm(head .. tag .. ".db", head .. tag .. ".out",
           head .. tag .. ".sql", head .. tag .. ".select")

    -- 插入
    lib.WriteAll(head .. tag .. ".sql", lib.SqlOf(lib.GteInsertContent(n, order)))
    local t0 = os.time()
    local out, code = lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".out")
    local cost = os.time() - t0

    if code ~= 0 then
        return false, ("插入退出码 %s"):format(tostring(code))
    end
    local succ = lib.Count(out, "SUCCESS")
    if succ ~= n then
        return false, ("成功 %d/%d"):format(succ, n)
    end

    -- 查询
    lib.WriteAll(head .. tag .. ".sql", "select\n.exit\n")
    local t1 = os.time()
    local sel, code2 = lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".select")
    local sel_cost = os.time() - t1

    if code2 ~= 0 then
        return false, ("select 退出码 %s"):format(tostring(code2))
    end

    local ids = lib.ParseIds(sel)
    if #ids ~= n then
        return false, ("行数 %d/%d"):format(#ids, n)
    end
    if not lib.Ascending(ids) then
        return false, "未严格递增"
    end
    if lib.HasDup(ids) then
        return false, "存在重复"
    end
    if ids[1] ~= 1 or ids[#ids] ~= n then
        return false, ("首尾 %d..%d"):format(ids[1], ids[#ids])
    end

    local size = 0
    local f = io.open(head .. tag .. ".db", "rb")
    if f then size = f:seek("end"); f:close() end

    return true, ("%d 行，插入 %ds / 查询 %ds，库 %d KB"):format(n, cost, sel_cost, math.floor(size / 1024))
end

local function mark(ok, detail, name)
    image = image .. (ok and "#" or "!")
    print(string.format("%s %s  %s", ok and "PASS" or "FAIL", name, detail or ""))
    return ok and 1 or 0
end

local function run(name, tag, n, order)
    local ok, detail = scale_case(tag, n, order)
    return mark(ok, detail, name)
end

local success = 0
success = success + run("T05 随机 2000",   "t05", 2000,   "rnd")
success = success + run("T06 随机 20000",  "t06", 20000,  "rnd")
success = success + run("T07 随机 100000", "t07", 100000, "rnd")

local expect = 3
if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end
print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
