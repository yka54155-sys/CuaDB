-- tests/run_all.lua
-- 依次运行各组测试；每组文件返回值：1 = 全通过，0 = 有失败
package.path = "lua_lib/?.lua"
local lib = require("lib")

-- 18-19（小扇出）与 22-24（构建/平台）需要改常量重编译或手工执行，不在此处运行
local run_list = {
    "t01-04.lua",   -- 插入顺序
    "t05-07.lua",   -- 规模
    "t08-12.lua",   -- 边界
    "t13-17.lua",   -- .btree 结构
    "t20-21.lua",   -- 持久化
    "t25-27.lua",   -- 元命令
    "t28-32.lua",   -- 健壮性
    "t33-34.lua",   -- 性能
}

local pass, failed = 0, {}

for _, file in ipairs(run_list) do
    print("== " .. file .. " ==")
    local ok, ret = pcall(dofile, file)
    if not ok then
        print("  异常: " .. tostring(ret))
        failed[#failed + 1] = file .. "（异常）"
    elseif ret ~= 1 then
        failed[#failed + 1] = file
    else
        pass = pass + 1
    end
end

print("")
print(string.format("总计: %d/%d 组通过", pass, #run_list))
for _, f in ipairs(failed) do
    print("失败: " .. f)
end

return (#failed == 0) and 1 or 0
