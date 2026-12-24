-- tests/t13-17.lua
-- 用 20000 行的库检查 .btree 的结构不变量
-- T13 叶子 cell 总数 / T14 叶子范围连续性 / T15 范围大小自洽
-- T16 内部节点范围覆盖（层叠性） / T17 页号唯一
package.path = "lua_lib/?.lua"
local lib = require("lib")

local head = "out/t13-17/"
local image = ""
local N = 20000

local function mark(ok, detail, name)
    image = image .. (ok and "#" or "!")
    print(string.format("%s %s  %s", ok and "PASS" or "FAIL", name, detail or ""))
    return ok and 1 or 0
end

-- 准备库（复用 t06 若存在，否则自建）
local db = head .. "t13.db"
lib.Rm(db, head .. "t13.sql", head .. "t13.btree")
if lib.ReadAll("out/t05-07/t06.db") ~= "" and io.open("out/t05-07/t06.db", "rb") then
    -- 复制太麻烦，直接自建，保证独立
end
lib.WriteAll(head .. "t13.sql", lib.SqlOf(lib.GteInsertContent(N, "rnd")))
lib.Exec(db, head .. "t13.sql", head .. "t13.out")

lib.WriteAll(head .. "t13.sql", ".btree\n.exit\n")
local bt = lib.Exec(db, head .. "t13.sql", head .. "t13.btree")
local nodes = lib.ParseBTree(bt)

local leaves, internals = {}, {}
local cell_sum = 0
local page_seen = {}
local page_dup = 0
for _, nd in ipairs(nodes) do
    if page_seen[nd.page] then page_dup = page_dup + 1 end
    page_seen[nd.page] = true
    if nd.kind == "leaf" then
        leaves[#leaves + 1] = nd
        cell_sum = cell_sum + nd.cells
    elseif nd.kind == "internal" then
        internals[#internals + 1] = nd
    end
end

local success = 0

-- T13 叶子 cell 总数 == N
success = success + mark(cell_sum == N,
    ("cell 合计 %d/%d（叶子 %d 个）"):format(cell_sum, N, #leaves), "T13 叶子 cell 总数")

-- T14 叶子范围连续覆盖 1..N
do
    local ok = (#leaves > 0)
    local prev = 0
    local bad = nil
    for _, nd in ipairs(leaves) do
        if nd.lo ~= prev + 1 then ok = false; bad = ("%d 之后出现 %d"):format(prev, nd.lo); break end
        prev = nd.hi
    end
    if ok and prev ~= N then ok = false; bad = ("末尾 %d，应为 %d"):format(prev, N) end
    success = success + mark(ok, bad or ("1..%d 连续"):format(N), "T14 叶子范围连续")
end

-- T15 每个叶子的范围大小 == cell 数（键连续时成立）
do
    local ok, bad = true, nil
    for _, nd in ipairs(leaves) do
        if nd.hi - nd.lo + 1 ~= nd.cells then
            ok = false
            bad = ("页 %d：范围 %d~%d 但 %d 条"):format(nd.page, nd.lo, nd.hi, nd.cells)
            break
        end
    end
    success = success + mark(ok, bad or "全部自洽", "T15 范围大小自洽")
end

-- T16 内部节点范围：根覆盖 1..N，且任意两个内部范围不相交或包含
do
    local ok, bad = true, nil
    if #internals == 0 then
        ok = false; bad = "没有内部节点"
    else
        local root = internals[1]
        if root.lo ~= 1 or root.hi ~= N then
            ok = false; bad = ("根范围 %d~%d"):format(root.lo, root.hi)
        end
        if ok then
            for i = 1, #internals do
                for j = i + 1, #internals do
                    local a, b = internals[i], internals[j]
                    local disjoint = (a.hi < b.lo) or (b.hi < a.lo)
                    local nested = (a.lo <= b.lo and a.hi >= b.hi)
                                or (b.lo <= a.lo and b.hi >= a.hi)
                    if not (disjoint or nested) then
                        ok = false
                        bad = ("%d~%d 与 %d~%d 部分重叠"):format(a.lo, a.hi, b.lo, b.hi)
                        break
                    end
                end
                if not ok then break end
            end
        end
    end
    success = success + mark(ok, bad or ("%d 个内部节点范围层叠"):format(#internals), "T16 内部范围覆盖")
end

-- T17 页号唯一
success = success + mark(page_dup == 0,
    ("节点 %d 个，重复页号 %d"):format(#nodes, page_dup), "T17 页号唯一")

local expect = 5
if success == expect then
    print(string.format("SUCCESS : [%d/%d](%s)", success, expect, image))
    return 1
end
print(string.format("FAILED : [%d/%d](%s)", success, expect, image))
return 0
