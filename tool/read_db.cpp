#include"../include/std.hpp"
#include"../include/Row.hpp"
#include"../include/Node.hpp"

int main(int argc,char* argv[])
{
    if(argc < 2)
    {
        std::printf("usage: read_page <db path>\n");
        return 1;
    }

    auto file = std::ifstream(argv[1], std::ios::ate | std::ios::binary);
    if(!file)
    {
        std::fprintf(stderr, "open failed: %s\n", argv[1]);
        return 1;
    }

    std::streamsize file_size = file.tellg();
    if(file_size <= 0)
    {
        std::fprintf(stderr, "empty or unreadable file: %s\n", argv[1]);
        return 1;
    }
    if(file_size % PAGE_SIZE != 0)
    {
        std::fprintf(stderr, "corrupt file: size %lld is not a multiple of %u\n",
                     static_cast<long long>(file_size), PAGE_SIZE);
        return 1;
    }

    file.seekg(0, std::ios::beg);
    std::vector<char> buf(static_cast<size_t>(file_size));
    if(!file.read(buf.data(), file_size))
    {
        std::fprintf(stderr, "read failed: %s\n", argv[1]);
        return 1;
    }

    const double size_kb = static_cast<double>(file_size) / 1024.0;
    const double size_mb = size_kb / 1024.0;
    const uint32_t page_count = static_cast<uint32_t>(file_size / PAGE_SIZE);

    std::printf("File size = %lld B (%.2f KB / %.2f MB)\n",
                static_cast<long long>(file_size), size_kb, size_mb);
    std::printf("Page num  = %u\n", page_count);

    for(uint32_t p = 0; p < page_count; ++p)
    {
        char* node = buf.data() + static_cast<size_t>(p) * PAGE_SIZE;
        std::printf("=========================================\n");
        std::printf("Page %u\n", p);
        std::printf("  Type   : %s\n", read_node_type(node) == NodeType::LEAF ? "leaf" : "internal");

        const uint32_t parent = read_parent_pointer(node);
        if(parent == INVALID_PAGE_NUM)
            std::printf("  Parent : INVALID\n");
        else
            std::printf("  Parent : %u\n", parent);
        std::printf("  Is root: %s\n", read_is_root(node) ? "yes" : "no");

        if(read_node_type(node) == NodeType::LEAF)
        {
            const uint32_t n = leaf_node_read_num_cells(node);
            std::printf("  Cells  : %u\n", n);
            for(uint32_t c = 0; c < n; ++c)
            {
                Row row{};
                deserialize_row(leaf_node_value(node, c), &row);
                std::printf("    [%u] key=%u -> %u | %s | %s\n",
                            c, leaf_node_read_key(node, c),
                            row.id, row.username, row.email);
            }
        }
        else
        {
            const uint32_t n = internal_node_read_num_keys(node);
            std::printf("  Keys   : %u\n", n);
            for(uint32_t c = 0; c < n; ++c)
                std::printf("    [%u] key=%u -> child page %u\n",
                            c, internal_node_read_key(node, c),
                            internal_node_read_child(node, c));
            std::printf("  Right  : child page %u\n", internal_node_read_right_child(node));
        }
    }

    return 0;
}