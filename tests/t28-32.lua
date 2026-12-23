-- tests/t28-32.lua
-- T28 重复主键 / T29 超长用户名 / T30 含空格用户名 / T31 空字段 / T32 未知 SQL
-- 判定：不许崩溃（退出码 < 128），行为如实记录
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t28-32/"
local image = ""

local function mark(ok, detail, name)
    image = image .. (ok and "#" or "!")
    print(string.format("%s %s  %s", ok and "PASS" or "FAIL", name, detail or ""))
    return ok and 1 or 0
end

-- 一次干净的执行：返回输出、退出码
local function run(tag, sql_text)
    lib.Rm(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".out")
    lib.WriteAll(head .. tag .. ".sql", sql_text)
    return lib.Exec(head .. tag .. ".db", head .. tag .. ".sql", head .. tag .. ".out")
end

local success = 0

-- T28 重复主键：同一 id 插两次
do
    local out, code = run("t28", "insert 1 a a@x\ninsert 1 b b@x\nselect\n.exit\n")
    local dup = lib.Count(out, "key is exist")
    local ok = (code == 0) and (dup == 1) and (#lib.ParseIds(out) == 1)
    success = success + mark(ok, ("重复提示 %d 次，select %d 行"):format(dup, #lib.ParseIds(out)), "T28 重复主键")
end

-- T29 超长用户名（40 字节 > 32 字节上限）
do
    local long = string.rep("a", 40)
    local out, code = run("t29", ("insert 1 %s e@x\nselect\n.exit\n"):format(long))
    local ok = (code == 0)
    local msg = out:find("SUCCESS", 1, true) and "插入成功（可能被截断）" or "未成功，程序未崩溃"
    success = success + mark(ok, ("退出码 %d，%s"):format(code, msg), "T29 超长用户名")
end

-- T30 用户名含空格（解析按空格切分，会错位）
do
    local out, code = run("t30", "insert 1 a b e@x\nselect\n.exit\n")
    local ok = (code == 0)
    success = success + mark(ok, ("退出码 %d，输出 %d 字节"):format(code, #out), "T30 用户名含空格")
end

-- T31 空用户名 / 空邮箱
do
    local out, code = run("t31", "insert 1  \nselect\n.exit\n")
    local ok = (code == 0)
    success = success + mark(ok, ("退出码 %d，输出 %d 字节"):format(code, #out), "T31 空字段")
end

-- T32 未知 SQL：报错但继续执行后续语句
do
    local out, code = run("t32", "hello world\nselect\n.exit\n")
    local ok = (code == 0) and (#out > 0)
    success = success + mark(ok, ("退出码 %d，输出 %d 字节"):format(code, #out), "T32 未知 SQL")
end

local expect = 5
if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end
print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
