-- tests/lua_lib/lib.lua
-- 测试公共库：路径、执行、统计、生成数据
local lib = {}

-- ---------- 平台与路径 ----------

function lib.Platform()
    return lib.IsWin() and "WIN" or "LINUX"
end

function lib.IsWin()
    return package.config:sub(1, 1) == "\\"
end

-- 本文件（tests/lua_lib/）所在目录
function lib.Dir()
    local p = debug.getinfo(1, "S").source
    if p:sub(1, 1) == "@" then p = p:sub(2) end
    return p:match("^(.*[/\\])") or "./"
end

-- 被测试的可执行文件路径（仓库 bin/ 下）
function lib.Exe()
    local p = lib.Dir() .. "../../bin/CuaDB"
    if lib.IsWin() then
        p = p .. ".exe"
        p = p:gsub("/", "\\")
    end
    return p
end

-- 构造 "CuaDB db < sql > out 2>&1" 命令
function lib.Cmd(db, sql, out)
    return string.format("%s %s < %s > %s 2>&1", lib.Exe(), db, sql, out)
end

-- 删除若干文件（跨平台）
function lib.Rm(...)
    for _, p in ipairs({...}) do
        os.remove(p)
        -- Windows 下删除前需关闭句柄，os.remove 失败时再试一次
        os.remove(p)
    end
end

-- ---------- 文件读写 ----------

function lib.ReadAll(path)
    local f = io.open(path, "r")
    if not f then return "" end
    local s = f:read("*a")
    f:close()
    return s
end

-- 创建目录（含上级）。Lua 标准库没有 mkdir，只能借 shell
function lib.Mkdirp(path)
    path = path:gsub("\\", "/")
    local dir = path:match("^(.*)/[^/]*$")
    if not dir or dir == "" then return end
    if lib.IsWin() then
        dir = dir:gsub("/", "\\")
        os.execute('if not exist "' .. dir .. '" mkdir "' .. dir .. '" 2>nul')
    else
        os.execute('mkdir -p "' .. dir .. '" 2>/dev/null')
    end
end

function lib.WriteAll(path, text)
    lib.Mkdirp(path)
    local f = assert(io.open(path, "w"), "无法写 " .. path)
    f:write(text)
    f:close()
end

-- 执行已有的 sql 文件，返回（输出内容, 退出码）
function lib.Exec(db, sql_path, out_path)
    local ok, how, code = os.execute(lib.Cmd(db, sql_path, out_path))
    return lib.ReadAll(out_path), code
end

-- 写 sql 文件并执行，返回（输出内容, 退出码）
function lib.Run(db, sql_text, out_path)
    local sql_path = out_path .. ".sql"
    lib.WriteAll(sql_path, sql_text)
    return lib.Exec(db, sql_path, out_path)
end

-- ---------- 统计 ----------

-- 子串出现次数（纯文本）
function lib.Count(s, needle)
    local i, n = 1, 0
    while true do
        local a, b = s:find(needle, i, true)
        if not a then break end
        n = n + 1
        i = b + 1
    end
    return n
end

-- select 输出中的 id 列表
-- 注意：必须逐行匹配。gmatch 里带 ^ 只会匹配整个字符串开头
function lib.ParseIds(s)
    local t = {}
    for line in s:gmatch("[^\r\n]+") do
        local id = line:match("^(%d+) |")
        if id then t[#t + 1] = tonumber(id) end
    end
    return t
end

-- 是否严格递增
function lib.Ascending(t)
    for i = 2, #t do
        if t[i] <= t[i - 1] then return false end
    end
    return true
end

-- 是否有重复
function lib.HasDup(t)
    local seen = {}
    for _, v in ipairs(t) do
        if seen[v] then return true end
        seen[v] = true
    end
    return false
end

-- 遍历一行行
function lib.Lines(s)
    local t = {}
    for line in s:gmatch("[^\r\n]+") do t[#t + 1] = line end
    return t
end

-- ---------- 生成输入 ----------

function lib.Shuffle(t, seed)
    math.randomseed(seed or 42)
    for i = #t, 2, -1 do
        local j = math.random(i)
        t[i], t[j] = t[j], t[i]
    end
    return t
end

-- 生成 count 条 insert，order = asc/desc/inter/rnd
function lib.GteInsertContent(count, order)
    order = order or "asc"
    local keys = {}
    if order == "asc" then
        for i = 1, count do keys[i] = i end
    elseif order == "desc" then
        for i = 1, count do keys[i] = count - i + 1 end
    elseif order == "inter" then
        local k = 0
        for i = 2, count, 2 do k = k + 1; keys[k] = i end
        for i = 1, count, 2 do k = k + 1; keys[k] = i end
    elseif order == "rnd" then
        for i = 1, count do keys[i] = i end
        lib.Shuffle(keys, 42)
    else
        error("未知 order: " .. tostring(order))
    end

    local t = {}
    for i = 1, #keys do
        t[#t + 1] = string.format("insert %d %du %d@.email\n", keys[i], keys[i], keys[i])
    end
    return t
end

-- 拼接成一段 sql 文本（末尾带 .exit）
function lib.SqlOf(lines)
    return table.concat(lines) .. ".exit\n"
end

-- ---------- 期望文件比较 ----------

function lib.CompareFiless(path1, path2)
    local s1, s2 = lib.ReadAll(path1), lib.ReadAll(path2)
    s1 = s1:gsub("\r\n", "\n")
    s2 = s2:gsub("\r\n", "\n")
    return s1 == s2
end

-- 归一化输出：去掉提示符前缀、统一换行
function lib.Norm(s)
    s = s:gsub("\r\n", "\n")
    s = s:gsub("CuaDB > ", "")
    return s
end

-- ---------- .btree 解析 ----------

-- 返回 { {page=, kind="internal"/"leaf", lo=, hi=, cells=, indent=}, ... }
function lib.ParseBTree(text)
    local nodes = {}
    local cur = nil
    for _, line in ipairs(lib.Lines(text)) do
        local indent = #(line:match("^(%s*)") or "")
        local page, kind, lo, hi = line:match("p(%d+)%s+(%a+)%s+node%s*:%s*(%d+)%s*~%s*(%d+)")
        if page then
            cur = { page = tonumber(page), kind = kind, lo = tonumber(lo),
                    hi = tonumber(hi), cells = 0, indent = indent }
            nodes[#nodes + 1] = cur
        elseif cur and line:find("|%-") then
            cur.cells = cur.cells + 1
        end
    end
    return nodes
end

-- ---------- 旧的兼容接口 ----------

function lib.GetFileName(min, max, front, back, have_zero)
    local t = {}
    for i = min, max do
        local n = tostring(i)
        if have_zero and i < 10 then n = "0" .. n end
        t[#t + 1] = front .. n .. "." .. back
    end
    return t
end

return lib
