-- tests/t01-04.lua
-- T01 升序 200 / T02 降序 200 / T03 交错 200 / T04 随机 200
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t01-t04/"
local image = ""
local expect_file = head .. "select_expect.sql"

-- 确保期望文件存在（首次运行时由 T01 的 select 输出录制）
local function ensure_expect()
    if lib.ReadAll(expect_file) ~= "" then return end
    lib.WriteAll(expect_file, lib.ReadAll(head .. "t01.select"))
end

-- 一轮完整流程：插入 → select → 与期望对比
local function one_round(tag, lines, n, check_select)
    lib.Rm(head .. tag .. ".db", head .. tag .. ".out",
           head .. tag .. ".sql", head .. tag .. ".select")

    -- 插入
    lib.WriteAll(head .. tag .. ".sql", lib.SqlOf(lines))
    local out, code = lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".out")
    if code ~= 0 then return false, ("插入退出码 %s"):format(tostring(code)) end
    if lib.Count(out, "SUCCESS") ~= n then
        return false, ("成功 %d/%d"):format(lib.Count(out, "SUCCESS"), n)
    end

    -- select
    lib.WriteAll(head .. tag .. ".sql", "select\n.exit\n")
    local sel, code2 = lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".select")
    if code2 ~= 0 then return false, ("select 退出码 %s"):format(tostring(code2)) end

    if check_select and not lib.CompareFiless(expect_file, head .. tag .. ".select") then
        return false, "select 输出与期望不一致"
    end
    return true
end

local function mark(ok)
    image = image .. (ok and "#" or "!")
    return ok and 1 or 0
end

function t01()
    local ok = one_round("t01", lib.GteInsertContent(200, "asc"), 200, false)
    ensure_expect()                     -- 用 T01 的结果作为期望基准
    if ok then
        ok = lib.CompareFiless(expect_file, head .. "t01.select")
    end
    return mark(ok)
end

function t02()
    return mark(one_round("t02", lib.GteInsertContent(200, "desc"), 200, true))
end

function t03()
    -- 交错：先插偶数 100 条，再插奇数 100 条
    lib.Rm(head .. "t03.db", head .. "t03.out", head .. "t03.sql", head .. "t03.select")

    local evens, odds = {}, {}
    for i = 2, 200, 2 do evens[#evens + 1] = ("insert %d %du %d@.email\n"):format(i, i, i) end
    for i = 1, 200, 2 do odds[#odds + 1] = ("insert %d %du %d@.email\n"):format(i, i, i) end

    lib.WriteAll(head .. "t03.sql", lib.SqlOf(evens))
    local out1, c1 = lib.Exec(head .. "t03.db", head .. "t03.sql", head .. "t03.out")

    lib.WriteAll(head .. "t03.sql", lib.SqlOf(odds))
    local out2, c2 = lib.Exec(head .. "t03.db", head .. "t03.sql", head .. "t03.out")

    lib.WriteAll(head .. "t03.sql", "select\n.exit\n")
    local _, c3 = lib.Exec(head .. "t03.db", head .. "t03.sql", head .. "t03.select")

    local ok = (c1 == 0) and (c2 == 0) and (c3 == 0)
        and lib.Count(out1, "SUCCESS") == 100
        and lib.Count(out2, "SUCCESS") == 100
        and lib.CompareFiless(expect_file, head .. "t03.select")

    return mark(ok)
end

function t04()
    return mark(one_round("t04", lib.GteInsertContent(200, "rnd"), 200, true))
end

local success = t01() + t02() + t03() + t04()
local expect = 4

if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end

print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
