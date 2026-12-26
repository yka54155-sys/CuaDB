#pragma once
#include"std.hpp"
#include <cstdint>

/**
 * @brief varint 编解码（变长整数，1~9 字节，大端组序）
 * @details 编码规则（与 SQLite 一致）：
 *          - 每字节低 7 位是数据，最高位（bit7）是续位标志：1 = 后面还有字节
 *          - 大端组序：高位组在前
 *          - 1~8 字节时，最后一字节的 bit7 恒为 0
 *          - 第 9 字节是特例：它不带标志，8 位全为数据，因此 8*7+8 = 64 位刚好装下 uint64
 * @note 本结构体只做“值 + 字节数”的封装；编码位置由调用方通过缓冲区维护
 */
struct varint
{
    uint64_t value;   ///< 编码/解码得到的值
    int      size;    ///< 占用的字节数，范围 1~9

    /**
     * @brief 把 v 编码成 varint 写入 p
     * @param p 输出缓冲区，至少 9 字节可写
     * @param v 要编码的值
     * @return value = 原始输入值（便于调用方核对），size = 写入的字节数（1~9）
     * @pre p 至少有 9 字节
     * @post p[0..size-1] 被写入，其余字节不受影响
     * @note 内部会移位消耗 v 的副本，所以返回值里保存的是开头的 original_v
     */
    static varint encode(uint8_t* p,uint64_t v)
    {
        uint64_t original_v = v;

        // 0 单独处理：一个字节 0x00
        if(v == 0)
        {
            p[0] = 0;
            return {.value = original_v,.size = 1};
        }

        // 超过 8 字节容量（有效位 > 56 位）：走 9 字节特例
        // 布局：p[0..7] 各存 7 位且全部带续位，p[8] 存低 8 位且不带续位
        if((v >> 56) != 0)
        {
            p[8] = static_cast<uint8_t>(v & 0xFF);
            v = v >> 8;
            for(int i = 7;i >= 0;--i)
            {
                p[i] = static_cast<uint8_t>((v & 0x7F) | 0x80);
                v = v >> 7;
            }
            return {.value = original_v,.size = 9};
        }

        // 1~8 字节：先从低到高收集各组，再倒序输出（高位组在前）
        int n = 0;
        uint8_t byte[9] = {};
        while(v)
        {
            // 先统一带上续位，最后把最低组（倒序后成为最后一个字节）的标志清掉
            byte[n++] = static_cast<uint8_t>((v & 0x7F) | 0x80);
            v = v >> 7;
        }
        byte[0] &= 0x7F;
        for(int i = 0;i < n;++i)
        {
            p[i] = byte[n - i - 1];
        }

        return {.value = original_v,.size = n};
    }

    /**
     * @brief 从 p 解码一个 varint
     * @param p 输入缓冲区，至少可读 9 字节
     * @return value = 解码出的值，size = 实际消耗的字节数（1~9）
     * @pre p 至少可读 9 字节
     * @note 第一遍扫描数出字节数 n，第二遍再按 n 拼接：
     *       n == 9 时第 9 字节取满 8 位，其余字节只取低 7 位
     * @warning 如果前 9 字节的续位都是 1（非法输入），按 9 字节解析并停止
     */
    static varint decode(const uint8_t* p)
    {
        // 第一遍：数出这条 varint 占几个字节（遇到 bit7=0 或数满 9 字节为止）
        uint64_t v = 0;
        int n = 0;
        for(int i = 0;i < 9;i++)
        {
            n++;
            if(!(p[i] & 0x80))
            {
                break;
            }
        }

        // 第二遍：按字节数拼接数值
        for(int i = 0; i < n;++i)
        {
            // 第 9 字节是无标志的 8 位数据
            if(n == 9 && i == 8)
            {
                v = v << 8;
                v = v | p[i];
            }
            // 其余字节：左移 7 位后并入低 7 位数据
            else
            {
                v = v << 7;
                v = v | (p[i] & 0x7F);
            }
        }
        return {.value = v,.size = n};
    }
};
