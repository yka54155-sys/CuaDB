#pragma once
#include "Node.hpp"
#include"Row.hpp"
#include"Pager.hpp"
#include"std.hpp"
/**
 * @brief 此文件为CuaDB项目中的表管理器
 * 
 */

 /**
  * @brief 用于打印B+树时的辅助结构体
  * @details 每帧都存储高度和页号，通过高度输出前置空格
  */
struct BTreePrintFrame
{
    uint32_t height;//记录当前帧的所在高度
    uint32_t page;//当前帧的页号
};

 /**
  * @brief 表管理器
  * @pre 必须有Pager,Node,Row
  * @details 用此管理器将具体的数据库操作过程封装，因此使用使用时只需要操作这个类的实例即可
  */
class Table
{
    private:
    /**
     * @brief 返回指定页中的最大的key值
     * @details 逻辑：
                先进行判定，如果是内部节点，则递归调用本函数，参数为内部节点的right child，
                如果是叶节点，则返回num cells - 1位置的key值
     * @param page_num 页号
     * @return uint32_t 最大key值
     */
    [[nodiscard]]uint32_t get_max_key(uint32_t page_num)
    {
        //page num必须合法
        assert((page_num != INVALID_PAGE_NUM)&&"Table::get_max_key: page num is INVALID_PAGE_NUM");

        //获取节点指针
        char* node = pager->get_page(page_num);
        
        //获取节点类型
        NodeType type = read_node_type(node);
        
        //如果是内部节点
        if(type == NodeType::INTERNAL)
        {
            //内部节点中最大key值在right child中
            //因此直接递归调用进入right child
            uint32_t right_child = internal_node_read_right_child(node);
            return get_max_key(right_child);
        }
        //如果是叶节点
        if(type == NodeType::LEAF)
        {
            //叶节点中最大key值就是最后一个cell的key
            //先用num cells获取最后一个cell的后一个位置
            //将num cells - 1获取到最后一个cell的位置
            uint32_t num_cells = leaf_node_read_num_cells(node);
            assert((num_cells > 0) && "Table::get_max_key: leaf node is empty.");
            return leaf_node_read_key(node, num_cells - 1);
        }

        throw std::runtime_error("Table::get_max_key: Unknown node type.");
    }
    
    /**
     * @brief 获取某一页的最小key值
     * @details 与 get_max_key 搭配可以得到该节点（子树）的 key 范围：
     *          一路沿 child[0] 下潜，到达最左叶子后取它的 0 号 cell 的 key
     * @param page_num 获取最小key值得页号
     * @return uint32_t 最小key值
     * @warning 空叶子（num_cells == 0）没有 key，会越界读取；调用前需保证子树非空
     */
    [[nodiscard]] uint32_t get_min_key(uint32_t page_num)
    {
        //获取页号
        uint32_t page = page_num;
        //循环迭代下潜
        while(1)
        {
            //将页号转换为节点地址
            char* node = pager->get_page(page);
            
            //如果这页是leaf 
            //直接返回0号cell得key值
            if(read_node_type(node) == NodeType::LEAF)
            {
                return leaf_node_read_key(node, 0);
            }
            //如果是internal
            //进入internal的0号child
            else
            {
                page = internal_node_read_child(node, 0);
            }

        }
    }

    /**
     * @brief 创建新的根节点，把当前根页改造成内部节点
     * @details 步骤：
     *          ① 分配一个新页，整页拷贝根页内容，作为新根的「左孩子」（原数据左半）；
     *          ② 左孩子的 is_root 置 0、parent 指向根页；
     *          ③ 传入的 right_child（分裂产生的右半页）parent 也指向根页；
     *          ④ 根页原地重新初始化为 INTERNAL：num_keys=1、cell0=(左孩子最大键, 左孩子)、right_child=右半页。
     *          ⑤ 若被拷到新页的原本是内部节点（根分裂发生在内部节点层），
     *             它自己原来的孩子们 parent 仍指着旧地址，必须逐个改指新页。
     * @param right_child 新根的 right child 页号，即分裂产生的右半页
     * @pre 根页（root_page_num）当前的 num_cells/num_keys 是分裂后的左半数据，且尚未变成内部节点
     * @post 根页类型变为 INTERNAL、is_root=1、parent=INVALID_PAGE_NUM；
     *       左孩子与右孩子的 parent 都等于 root_page_num；
     *       内部节点被搬走时，其全部直接孩子（含 right_child）的 parent 等于新页号
     * @note 根页号固定为 0，因此不需要“以哪个节点为主”的参数
     * @note 第 ⑤ 步只在"根分裂发生在内部节点层"时才执行——叶子层没有孩子，无需处理。
     *       漏掉这一步会让多层树里部分孩子的 parent 指回旧页，后续 next_leaf_page 上溯、
     *       以及分裂时找父节点都会走错。
     */
    void create_new_root(uint32_t right_child)
    {
        //获取未使用的页
        uint32_t new_page = pager->get_unused_page();
        char* new_node = pager->get_page(new_page);
        char* zero_node = pager->get_page(root_page_num);
        char* right_child_node = pager->get_page(right_child);
        //迁移0页的内容
       std::memcpy(new_node,zero_node,PAGE_SIZE);
        //更改新节点的is root、parent pointer
        write_is_root(new_node, false);
        write_parent_pointer(new_node, root_page_num);
        //更改right child的parent pointer
        write_parent_pointer(right_child_node, root_page_num);
        //将0页初始化为root node
        internal_node_initialize(zero_node,{.is_root = true,.num_keys = 1,.right_child = right_child});
        //使用get_max_key设置新root的唯一cell
        uint32_t cell_key = get_max_key(new_page);
        internal_node_write_key(zero_node, 0,cell_key);
        internal_node_write_child(zero_node,0,new_page);

        //第 ⑤ 步：如果被搬到新页的原本是内部节点，它是带孩子的，
        //这些孩子的 parent 目前还指着「旧的根本」= 现在的新根页，必须逐个改指新页。
        //叶子节点没有孩子，不会进入这个分支。
        if(read_node_type(new_node) == NodeType::INTERNAL)
        {
            //先处理 right_child：它不在 cell 数组里，单独一条
            uint32_t new_num_keys = internal_node_read_num_keys(new_node);
            uint32_t new_right_child_page = internal_node_read_right_child(new_node);
            char* new_right_child_node = pager->get_page(new_right_child_page);
            write_parent_pointer(new_right_child_node, new_page);
            //再处理 cell[i] 里的每个孩子，倒序无所谓，这里对所有孩子都改一遍
            for(int32_t i = new_num_keys - 1;i >=0 ;--i)
            {
                uint32_t child_page = internal_node_read_child(new_node, i);
                char* child_node = pager->get_page(child_page);
                write_parent_pointer(child_node, new_page);
            }
        }
        
    }

    /**
     * @brief 传入页号后返回该页在B+树逻辑中的下一页的页号
     * @details 只做"找下一个叶子页"这一件事，返回页号而不是迭代器，调用方自己去组装 (页号, 0)。
     *          分两种情形：
     *          - 自己是父节点的 right_child：本层没有右兄弟，把 page 换成 parent，上溯一层再找
     *          - 自己是父节点的某个 cell：右兄弟就是 cell[i+1]，若 i 已是最后一个 cell 则取 right_child
     *          找兄弟时靠"父节点里的分界键"定位自己：max_key = get_max_key(page)，
     *          再用 internal_node_find_idx 找到第一个 >= max_key 的 cell，那条就是自己。
     *          这样比扫描父节点的全部 child 页号更快，前提是下面的不变量成立。
     *          拿到兄弟页后必须再一路下潜 child[0] 到叶子——三层及以上的树里，兄弟本身可能是内部节点。
     *
     * @note 依赖的不变量：内部节点 cell[i].key 恰好等于 child[i] 子树的最大 rowid。
     *       该不变量在插入时不会被破坏（查找按"第一个 >= k"路由，能落入某个孩子的键
     *       必然不超过它在父节点里的分界键，因此子树最大值不会变大；只有最右孩子才会变大，
     *       而最右孩子没有对应的键）。分裂时需要同步维护：旧页的最大值变小要改键，
     *       新页要在父节点里插入一条 (新页最大键, 新页) 的 cell。
     *       一旦这个不变量被破坏（例如 Part 13 的父节点更新写错），本函数的定位就会跳到错误的兄弟，
     *       而 operator++ 不会报错——所以在父节点里定位后建议断言 cell_num < parent_keys。
     *
     * @warning 该实现依赖父指针 read_parent_pointer，与"页头是否有 parent"强绑定；
     *          将来若按 SQLite 标准去掉 parent、改为游标路径栈，本函数整体由 Cursor::move_to_next_leaf 取代。
     * @warning 父节点里没有键可用于叶子被删空的情形：删除做出来后可能出现空叶子，
     *          get_max_key 会触发断言（空叶子没有最大键），届时要与删除/合并一起重做定位方式。
     *
     * @param page_num 需要获取下一页的页号
     * @return uint32_t 下一页页号，如果为INVALID_NUM_PAGE说明该页为最后一页
     */
    uint32_t next_leaf_page(uint32_t page_num)
    {
        uint32_t page = page_num;
        while(1)
        {
            //判断本页是否为最右页
            //如果本页是整个Table的最后一页
            //返回INVALID_PAGE_NUM
            char* node = pager->get_page(page);
            uint32_t parent_page = read_parent_pointer(node);
            if(parent_page == INVALID_PAGE_NUM)
            {
                return INVALID_PAGE_NUM;
            }

            //判断本页是不是当前子树的最后一页
            //也就是虽然是right child但是可以移动到下一页
            //如果能够移动，那么先移动到parent重新定位
            char* parent_node = pager->get_page(parent_page);
            if(page == internal_node_read_right_child(parent_node))
            {
                page = parent_page;
                continue;
            }

            //定位下一页位置
            //获取当前页的最大key值用于在parent中定位位置
            uint32_t max_key = get_max_key(page);

            //从parent中获取当前页的位置：cell num
            uint32_t cell_num = internal_node_find_idx(parent_node, max_key);
            
            //获取parent的key总数
            //用于判断下一页是cell中的一员还是该移动到right child了
            uint32_t parent_keys = internal_node_read_num_keys(parent_node);


            //如果cell num == parent keys - 1
            //也就是当前页正好是right child的前一页的话
            //那么下一页就是right child了
            uint32_t next;
            if(cell_num + 1 == parent_keys)
            {
                next = internal_node_read_right_child(parent_node);
            }
            //如果cell num  < parent keys - 1
            //也就是说当前页还属于cell部分
            //那么直接返回当前页的位置+1的页号
            else
            {
                next = internal_node_read_child(parent_node, cell_num + 1);    
            }

            while(read_node_type(pager->get_page(next)) == NodeType::INTERNAL)
            {
                next = internal_node_read_child(pager->get_page(next), 0);
            }

            return next;
            
        }
    }
        /**
     * @brief 叶节点分裂并插入函数
     * @details 
     * @pre 调用前该页的 num_cells 必须恰好等于 @Node.hpp 中的 LEAF_NODE_MAX_CELLS（即已写满）
     * @param page_num 进行操作的页
     * @param cell_num 需要插入的位置
     * @param key 插入的key值
     * @param r 插入的Row值
     */
    void leaf_node_split_and_insert(uint32_t page_num,uint32_t cell_num,uint32_t key,const Row& r)
    {
        //分裂
        char* old_node = pager->get_page(page_num);//获取当前页地址
        uint32_t new_page_num = pager->get_unused_page();//保存新节点的页号，用于创建新root node时作为right child传入
        char* new_node = pager->get_page(new_page_num);//获取一个还没使用的页的地址

        leaf_node_initialize(new_node,{.parent_pointer = read_parent_pointer(old_node)});//新页与旧页是兄弟（同一层），父指针直接抄旧页；根分裂时这里继承 INVALID，随后由 create_new_root 改成根页号

        //迁移cell，逻辑：
        //从旧页的最后一个cell开始迁移，依次往上
        //使用LEAF_NODE_LEFT_SPLIT_COUNT作为基准
        //判断当前位置的cell放到旧页还是新页
        //如果这个cell是后半部分，即13个cell中的编号7~13
        //那么需要迁移到新节点
        //如果这个cell在前半部分，那么则位于旧页
        //计算好cell位于哪页后需要判断cell在页中的具体编号
        //使用LEAF_NODE_LEFT_SPLIT_COUNT对当前这个cell的编号取模
        //例如当前编号为13的cell，用7对其取模
        //能够得出这个cell需要放到新节点的编号为6的位置
        //12号放到新节点的编号为5的位置
        //7号放到新节点的编号为0的位置（7 不满足 i < LEFT_SPLIT_COUNT，所以进新节点）
        //需要注意的是，在此过程中需要同时检查当前这个cell的位置是不是新插入的cell需要插入的位置
        for(int32_t i = LEAF_NODE_MAX_CELLS; i >= 0;--i)
        {
            //确定当前cell的写入位置
            char* destination_node;
            //如果是前半部分
            //目标为旧节点
            if(i < LEAF_NODE_LEFT_SPLIT_COUNT)
            {
                destination_node = old_node;
            }
            //如果是后半部分
            //目标是新节点
            else
            {
                destination_node = new_node;
            }

            //提前计算迁移后cell在node中的编号
            //使用取模方法
            uint32_t index_within_node = i % LEAF_NODE_LEFT_SPLIT_COUNT;

            //获取具体写入的目标地址，cell的地址
            char* destination = leaf_node_cell(destination_node, index_within_node);
            
            //判断当前位置是不是新插入的cell需要插入的位置
            //如果是的话则直接使用序列化在对应地址写入cell
            if(i == cell_num)
            {
                //写入key值
                leaf_node_write_key(destination_node, index_within_node,  key);
                //写入value值
                serialize_row(leaf_node_value(destination_node, index_within_node),r);
            }

            //如果当前位置在需要插入的位置的后面
            //那么需要搬移i - 1位置的cell
            //因为新cell的插入会使新cell后面的所有cell位置+1
            else if(i > cell_num)
            {
                std::memcpy(destination,leaf_node_cell(old_node,i - 1),LEAF_NODE_CELL_SIZE);
            }

            //如果当前位置在需要插入的位置的前面
            //那么直接迁移即可
            else 
            {
                std::memcpy(destination, leaf_node_cell(old_node, i), LEAF_NODE_CELL_SIZE);
            }
        }

        //更新两个节点的num cells的值
        //注意：左半部分进的是 old_node，右半部分进的是 new_node，
        //所以 old 写 LEFT、new 写 RIGHT，写反了在 LEFT==RIGHT 时看不出来
        leaf_node_write_num_cells(old_node, LEAF_NODE_LEFT_SPLIT_COUNT);
        leaf_node_write_num_cells(new_node, LEAF_NODE_RIGHT_SPLIT_COUNT);

        //如果旧节点是根节点
        //使用create_new_root函数新建根节点并迁移已创建的节点
        if(read_is_root(old_node))
        {
            //创建新的根节点   
            create_new_root(new_page_num);
            return;
        }
        //如果旧节点不是根节点
        //把「旧页的分界键修正」+「新页登记」一并交给 update_parent_cell 处理，
        //它内部会先用页号在父节点里找到旧页、把键改成变小后的值，再插入新页。
        else 
        {
            update_parent_cell(page_num,new_page_num);
        }
    }

    /**
     * @brief 内部节点分裂：把满的内部节点拆成两页，并把新插入的 (k, child) 放到正确的一页
     * @details 与叶子分裂同构，区别在于内部节点的 cell 是「键 + 子页号」，拆分时还要维护孩子们的 parent。
     *          步骤：
     *          ① 新页初始化：parent 沿用旧页（根分裂时由 create_new_root 改成根页号），
     *             right_child 先直接继承旧页的 right_child；
     *          ② 把「旧页原有的 INTERNAL_NODE_MAX_CELLS 条 cell + 新插入的这一条」共 MAX+1 条，
     *             按 key 顺序分配：前 LEFT 条留旧页、后 RIGHT 条进新页；
     *          ③ 写两页的 num_keys；
     *          ④ 新页里所有孩子的 parent 改指新页（含它的 right_child）；
     *          ⑤ 旧页原来的最后一个孩子被挤到新页那边后，旧页少一个孩子，
     *             于是把旧页最后一个 cell 的 child 提升为旧页的新 right_child，num_keys 再减一；
     *          ⑥ 旧页是根 → create_new_root；否则 → update_parent_cell（顺带修正旧页在父里的键）。
     *
     * @note 为什么用 i % INTERNAL_NODE_SPLIT_LEFT_COUNT 算新位置：
     *       迁移是从大下标往小下标倒着走的，i 落在后半段时，它在目标页里的编号
     *       正好等于 i 减去 LEFT 的倍数，取模即可，不需要额外变量记录已写条数。
     * @note 第 ⑤ 步是内部节点分裂独有的：B+ 树的不变量是「n 条键 ⟺ n+1 个孩子」，
     *       旧页少了一条 cell，就必须少一个孩子，否则键与孩子数对不上。
     *
     * @param page_num 需要分裂的内部节点页号
     * @param cell_num 新 cell 应插入的位置（由 internal_node_find_idx 得到）
     * @param k        新 cell 的键
     * @param child    新 cell 指向的子页号
     * @pre  page_num 的 num_keys 已达到 INTERNAL_NODE_MAX_CELLS
     * @post 旧页与新页都满足「键数 = 孩子数 - 1」，所有孩子的 parent 指向各自所属的页
     */
    void internal_node_split_and_insert(uint32_t page_num , uint32_t cell_num , uint32_t k, uint32_t child)
    {
        char* old_node = pager->get_page(page_num);
        uint32_t new_page = pager->get_unused_page();
        char* new_node = pager->get_page(new_page);

        //① 新页的 parent：非根时与旧页同级（同一个父亲）；是根时先填旧页号，
        //   随后 create_new_root 会把它改成新的根页号（仍然是 page_num，因为根页号固定为 0）
        bool is_root = read_is_root(old_node);
        uint32_t new_parent;
        if(is_root)
        {
            new_parent = page_num;
        }
        else 
        {
            new_parent = read_parent_pointer(old_node);
        }

        //right_child 先继承旧页的，第 ⑤ 步会把旧页的 right_child 换成另一个孩子
        internal_node_initialize(new_node,{.parent_pointer = new_parent,.right_child = internal_node_read_right_child(old_node)});
        
        //② 倒序迁移 MAX+1 条（旧页 MAX 条 + 新插入 1 条），i 同时充当"源位置"与"分界判断"
        for(int32_t i = INTERNAL_NODE_MAX_CELLS; i >= 0;--i)
        {
            //确定当前cell的写入位置
            char* destination_node;
            uint32_t destination_page;
            //如果是前半部分
            //目标为旧节点
            if(i < INTERNAL_NODE_SPLIT_LEFT_COUNT)
            {
                destination_node = old_node;
                destination_page = page_num;
            }
            //如果是后半部分
            //目标是新节点
            else
            {
                destination_node = new_node;
                destination_page = new_page;
            }

            //提前计算迁移后cell在node中的编号
            //使用取模方法：i 在后半段时 i % LEFT 就是它在目标页里的下标
            uint32_t index_within_node = i % INTERNAL_NODE_SPLIT_LEFT_COUNT;

            //获取具体写入的目标地址，cell的地址
            char* destination = internal_node_cell(destination_node, index_within_node);
            
            //当前位置就是要插入的新 cell：直接写键与孩子，不搬旧数据
            if(i == cell_num)
            {
                internal_node_write_key(destination_node, index_within_node, k);
                internal_node_write_child(destination_node, index_within_node, child);
            }
            //当前位置在新 cell 之后：源数据要跳过被新 cell 挤开的那一格，所以取 i-1
            else if (i < cell_num)
            {
                std::memcpy(destination,internal_node_cell(old_node, i),INTERNAL_NODE_CELL_SIZE);
            }
            //当前位置在新 cell 之前：源数据与目标位置一一对应
            else
            {
                std::memcpy(destination,internal_node_cell(old_node, i - 1),INTERNAL_NODE_CELL_SIZE);
            }
        
        }

        //③ 写两页的键数：前 LEFT 条留旧页、后 RIGHT 条进新页
        //注意：左半部分进的是 old_node，右半部分进的是 new_node，
        //所以 old 写 LEFT、new 写 RIGHT，写反了在 LEFT==RIGHT 时看不出来
        internal_node_write_num_keys(old_node, INTERNAL_NODE_SPLIT_LEFT_COUNT);
        internal_node_write_num_keys(new_node, INTERNAL_NODE_SPLIT_RIGHT_COUNT);

        //④ 新页里的孩子（含它的 right_child）都换了父亲，parent 全部改指 new_page。
        //   不做这一步，这些孩子的 parent 会指回旧页，之后上溯/分裂都会走错。
        write_parent_pointer(pager->get_page(internal_node_read_right_child(new_node)), new_page);
        for(int32_t i = INTERNAL_NODE_SPLIT_RIGHT_COUNT - 1;i >= 0;--i)
        {
            uint32_t child_page = internal_node_read_child(new_node, i);
            char* child_node = pager->get_page(child_page);
            write_parent_pointer(child_node, new_page);
        }

        //⑤ 旧页原来有 LEFT 条 cell、LEFT+1 个孩子；第 ② 步只保留了前 LEFT 条 cell，
        //   少了的那一个孩子正好是「旧页最后一条 cell 所指的孩子」。
        //   于是把它提升为旧页的新 right_child，再把 num_keys 减一，
        //   这样旧页仍然是「n 条键 + n+1 个孩子」。
        uint32_t old_right_child_page = internal_node_read_child(old_node, INTERNAL_NODE_SPLIT_LEFT_COUNT - 1);
        internal_node_write_right_child(old_node, old_right_child_page);
        uint32_t old_num_keys = internal_node_read_num_keys(old_node);
        internal_node_write_num_keys(old_node, old_num_keys - 1);

        //⑥ 分裂的这页是根 → 造新根；否则把这页的新兄弟登记到父节点
        //   （update_parent_cell 内部会先修正旧页在父节点里的分界键）
        if(is_root)
        {
            create_new_root(new_page);
        }
        else
        {
            update_parent_cell(page_num,new_page);
        }
        
    }

    /**
     * @brief 把一个分裂出来的新页登记到父节点，并修正旧页在父节点里的分界键
     * @details 分裂之后父节点要知道两件事，顺序不能反：
     *          ① 旧页的最大键变小了，父节点里那条 (旧键 → 旧页) 必须改成 (新最大键 → 旧页)；
     *          ② 新页要作为一条新的 (新页最大键 → 新页) 登记进来；
     *             若新页的最大键比当前 right_child 还大，则新页接任 right_child，
     *             原 right_child 降级成一条普通 cell。
     *
     * @note 为什么第 ① 步要用「页号」在父节点里找，而不是用「旧键」二分：
     *       本函数被调用时旧页已经分裂完，get_max_key(old_page) 拿到的是变小后的值，
     *       用旧键去二分的前提——"父节点里的键此刻仍然精确"——恰恰是这次要修的东西。
     *       用页号扫一遍 child 数组（最多 510 次整数比较）不依赖键的正确性，更稳。
     * @note 为什么必须先 ① 后 ②：
     *       若先插新页，internal_node_find_idx(parent, 新页最大键) 会先命中旧页那条
     *       还没改的旧键，于是新 cell 被插到旧页左边，父节点的键序当场错乱。
     * @note old_page 是父节点的 right_child 时跳过 ①：right_child 不存键，
     *       它会在 ② 的降级分支里被写成一条普通 cell，那时写入的键正好是它的真实最大键。
     *
     * @param old_page 发生分裂的原页（叶子或内部节点都适用）
     * @param new_page 分裂产生的新页
     * @pre  old_page 与新页共享同一个父节点
     * @post 父节点的每个 cell 键都精确等于对应子树的最大 rowid；
     *       新页在父节点里有明确归属（cell 或 right_child 其一）
     */
    void update_parent_cell(uint32_t old_page,uint32_t new_page)
    {
        //需要将哪页更新到父节点
        //获取需要更新父节点的那页
        char* new_node = pager->get_page(new_page);
        uint32_t new_max_key = get_max_key(new_page);
        //实际插入的cell值
        //先初始化为当前这页
        uint32_t insert_key = new_max_key;
        uint32_t insert_child = new_page;

        //获取传入的这页的父节点
        uint32_t parent_page = read_parent_pointer(new_node);
        char* parent_node = pager->get_page(parent_page);
        
        //读取父节点的右孩子的最大key值并比较大小
        uint32_t parent_right_child = internal_node_read_right_child(parent_node);
        uint32_t parent_right_child_max_key = get_max_key(parent_right_child);
     
        //① 先修正旧页在父节点里的分界键。
        //为什么必须做：分裂把旧页的右半搬走了，旧页的最大键变小了，
        //而父节点里登记的仍是分裂前那个大键。不修的话：
        //   - 父节点会出现两条键相同的 cell（旧页、新页各一条）
        //   - 查找会把本该落在新页的键路由到旧页，最终可能返回一个"非最右叶子的末尾位置"
        //   - select 依赖键序遍历，会永远走不到 end()，表现为死循环
        //定位方式：扫 child 数组比页号，不用键二分（详见函数头的 @note）
        if(old_page != parent_right_child)
        {
            for(int32_t i = internal_node_read_num_keys(parent_node) - 1;i >= 0;--i)
            {
                uint32_t child = internal_node_read_child(parent_node, i);
                if(child == old_page)
                {
                    uint32_t max_key = get_max_key(child);
                    internal_node_write_key(parent_node, i, max_key);
                    break;
                }
            }
        }

        //② 再登记新页：如果新页的最大key值大于父节点当前 right_child 的最大key，
        //说明新页应该接任 right_child，而原 right_child 降级成一条普通 cell 插进去
        if(new_max_key > parent_right_child_max_key)
        {
            insert_key = parent_right_child_max_key;
            insert_child = parent_right_child;
            internal_node_write_right_child(parent_node, new_page);
        }  


        //获取父节点的目前的cell数量
        //获取插入内容需要插入的位置
        uint32_t parent_num_keys = internal_node_read_num_keys(parent_node);
        uint32_t cell_num = internal_node_find_idx(parent_node, insert_key);
        
        //父节点也满了：先分裂父节点，再由它把这条 cell 放到该去的一侧
        if(parent_num_keys >= INTERNAL_NODE_MAX_CELLS)
        {
            
            internal_node_split_and_insert(parent_page, cell_num, insert_key, insert_child);
        }
        //父节点还有空间：直接插在定位到的位置
        else
        {
            internal_node_insert(parent_node, cell_num, insert_key, insert_child);
        }

    }

    /**
     * @brief 打印internal node节点情况
     * @details 与leaf_node_print配合供btree_print使用
     * @pre frame.page 指向的必须是 internal 节点（由 btree_print 判断类型后调用）
     * @param out 输出位置
     * @param frame 需要打印的节点情况
     */
    void internal_node_print(std::ostream& out,const BTreePrintFrame& frame)
    {
        //通过frame计算前置空格数量
        std::string space = "";
        for(uint32_t i = 0; i < frame.height;++i)
        {
            space += "  ";
        }
        out << space;//打印前置空格

        //打印节点情况,例：|_ p0 internal node : 1~100
        //包括页号，节点类型和key值范围
        out << std::format("|_ p{} internal node : {}~{}\n",frame.page,get_min_key(frame.page),get_max_key(frame.page));
    }

    /**
     * @brief 打印leaf node节点情况
     * @details 与internal_node_print配合供btree_print使用
     * @pre frame.page 指向的必须是 leaf 节点（由 btree_print 判断类型后调用）
     * @param out 输出位置
     * @param frame 需要打印的节点情况
     */
    void leaf_node_print(std::ostream& out,const BTreePrintFrame& frame)
    {
        //获取节点地址
        char* node = pager->get_page(frame.page);

        //计算前置空格数量
        std::string space = "";
        for(uint32_t i = 0; i < frame.height;++i)
        {
            space += "  ";
        }

        //打印前置空格
        out << space;

        //打印leaf node 的情况，例：|_ p1 leaf node : 1~7
        //包括页号，节点类型、key值范围
        out << std::format("|_ p{} leaf node : {} ~ {}\n",frame.page,get_min_key(frame.page),get_max_key(frame.page));
        
        //打印leaf node 的cell
        //格式：|- 0 : 1
        //cell号 ： key值
        for(uint32_t i = 0;i < leaf_node_read_num_cells(node);++i)
        {
            out << space;
            out << std::format("  |- {} : {}\n",i,leaf_node_read_key(node, i));
        }
        
    }

    public:
    uint32_t root_page_num{0};//根节点页的位置
    std::unique_ptr<Pager> pager;//页处理器实例
    


    /**
     * @brief Table的迭代器
     * @details 提供 STL 迭代器所需的 traits，对外表现为「按 key 升序逐行遍历整张表」，
     *          内部跨页靠 Table::next_leaf_page（父指针上溯 + 下潜到最左叶子）。
     *          reference 是值语义（Row）：operator* 每次反序列化一份副本返回。
     * @warning 写入操作不支持 *it，必须使用 write() 写入；
     *          遍历期间不得修改树结构（插入/分裂会使已持有的迭代器失效）。
     */
    class iterator
    {
        public:
        /**
         * @brief 以下是标准迭代器属性定义部分，便于后续可以直接使用STL算法库
         * 
         */
        using iterator_category = std::input_iterator_tag;
        using value_type = Row;
        using difference_type = std::ptrdiff_t;
        using pointer = Row*;
        using reference = Row;
        
        /**
         * @brief 迭代器构造函数
         * 
         * @param table 迭代器指向哪个表
         * @param page_num 迭代器指向的页
         * @param cell_num 迭代器指向的具体条目
         */
        iterator(Table& table,uint32_t page_num,uint32_t cell_num) : table(table),page_num(page_num),cell_num(cell_num)
        {

        }

        /**
         * @brief 迭代器用于写入的函数
         * @details 同时写入 key（r.id）与 value（序列化后的 Row）；页满时转去分裂
         * @param r 写入的内容
         */
        void write(const Row& r)
        {
            //如果写入时发现当前节点的cell数量已经大于等于一个节点最大能够承载的数量（LEAF_NODE_MAX_CELLS）
            //需要调用leaf_node_split_and_insert函数对该节点进行分裂后插入的操作
            if(leaf_node_read_num_cells(node()) >= LEAF_NODE_MAX_CELLS)
            {
                table.leaf_node_split_and_insert(page_num,cell_num,r.id,r);
                return;
            }

            //如果当前节点数量没有大于等于最大值
            //直接进行插入操作
            leaf_node_insert(node(),  cell_num, r.id, r);
        }

        /**
         * @brief 解操作实现，*it
         * @warning 目前只能进行读操作，无法进行写入，返回的也只是个值
         * @return Row 返回的Row值
         */
        Row operator*() const
        {
            Row r{};
            //使用slot()获取cell中value的地址
            //然后用反序列化写进返回值
            deserialize_row(slot(),&r);
            return r;
        }

        /**
         * @brief 前置++，++it
         * @details 迭代器在整棵 B+ 树的逻辑顺序上前进一格，跨页规则：
         *          - 页内还有下一条：cell_num + 1，O(1)
         *          - 已在本叶最后一条：交给 next_leaf_page 找下一个叶子，跳过去并把 cell_num 归 0
         *          - 已经是全表最后一条：把 cell_num 置为 num_cells，
         *            使 (page_num, cell_num) 恰好等于 end()，range-for 的比较随之结束
         * @note 用 cell_num + 1 >= num_cells 而不是 cell_num >= num_cells - 1：
         *       num_cells 是无符号数，为 0 时 num_cells - 1 会回绕成 0xFFFFFFFF，
         *       条件将永远为假，空页上会一路越界读下去
         * @note 对已经是 end() 的迭代器再次 ++ 是幂等的：next_leaf_page 返回 INVALID，
         *       又会把 cell_num 设回 num_cells，不会越界（STL 语义上这属于误用，这里做安全处理）
         * @warning end() 目前定义为"最右叶子的 num_cells 位置"，靠"末尾那条 ++ 之后恰好等于它"来终止遍历。
         *          这个等式依赖"没有删除"：一旦出现空叶子或非最右叶子上的尾后位置，就必须改用
         *          INVALID_PAGE_NUM 作哨兵表示 end()
         * @return iterator& 返回操作后的迭代器
         */
        iterator& operator++()
        {
            //判断是否到达本页末尾
            //cell num只能到达0~(num cells - 1)
            uint32_t num_cells = leaf_node_read_num_cells(node());
            //此处使用cell num + 1 >= num cells
            //而不是cell num >= num cells - 1
            //因为当num cells为 0 时，num cells - 1会变成0xFFFFFFF，if语句将永远为假
            if(cell_num + 1 >= num_cells)
            {
                uint32_t next_page = table.next_leaf_page(page_num);
                if(next_page == INVALID_PAGE_NUM)
                {
                    cell_num = num_cells;
                    return *this;
                }
                page_num = next_page;
                cell_num = 0;
                return *this;
            }

            cell_num++;
            return *this;
        }

        /**
         * @brief 后置++，it++
         * @details 语义与前置++完全相同，只是先保存副本、前进后再把副本返回；
         *          直接复用前置版，避免两处跨页逻辑各写一遍而走偏
         * @return iterator 返回的是++前的值，不是索引
         */
        iterator operator++(int)
        {
            //先拷贝旧值
            //迭代器前进
            //返回旧值
            iterator old = *this;
            ++*this;
            return old;
        }

        /**
         * @brief 不等于，！=
         * 
         * @param other 等号后面的值，必须也是迭代器
         * @return true 不等于
         * @return false 等于
         */
        bool operator!=(const iterator& other) const
        {
            //只有cell位置和page页号完全相同的情况下返回false
            return this->cell_num != other.cell_num || this->page_num != other.page_num;
        }

        /**
         * @brief 等于，==
         * 
         * @param other 等号右侧迭代器
         * @return true 等于
         * @return false 不等于
         */
        bool operator==(const iterator& other) const
        {
            //只有cell位置和page页号完全相同时返回true
            return this->cell_num == other.cell_num && this->page_num == other.page_num;
        }

        /**
         * @brief 获取当前迭代器指向的cell的key值
         * @pre 迭代器必须指向一个真实存在的 cell；对 end()，或对"指向叶内
         *      num_cells（最后一个 cell 之后）"的位置调用都属于误用
         * @warning 用运行期断言 assert 检查越界；NDEBUG 构建下断言失效，
         *          越界读会读到陈旧字节而不会报错
         * @return uint32_t key值
         */
        uint32_t key() const
        {
            //使用运行期断言
            //如果迭代器指向的cell的编号超出迭代器指向的节点实际拥有的cell数量
            //直接报错（release 构建下 assert 被移除）
            assert(cell_num < leaf_node_read_num_cells(node()) && "Error , you can't use key() in end().");
            return  leaf_node_read_key(node(), cell_num); 
        }

        private:
        Table& table;//迭代器指向的表
        uint32_t page_num;//迭代器指向的页
        uint32_t cell_num;//迭代器指向的具体条目

        /**
         * @brief 获取当前迭代器指向的节点真实地址
         * 
         * @return char* 节点的地址
         */
        char* node() const
        {
            return table.pager->get_page(page_num);
        }

        /**
         * @brief 获取当前指向的cell的value地址
         * @pre 需要node()函数先获取当前节点地址
         * @return char* 迭代器指向的cell的value部分的地址
         */
        char* slot() const
        {   
            //先用node()函数获取当前节点地址
            //将节点地址和cell_num传入leaf_node_value获取具体的value部分的地址
            char* row_pos = leaf_node_value(node(),cell_num);
            return row_pos;
        }
    };

    
    /**
     * @brief Table构造函数
     * 
     * @param path 数据库文件的位置，会传给Pager处理
     */
    Table(const std::string& path)
    {
        //实例化Pager打开数据库文件
        pager = std::make_unique<Pager>(path);
        
        
        root_page_num = 0;//将根页设为第0页

        /*
        如果当前数据库的实际页数为0
        使用Pager->get_page 获取第0页地址
        */
        if(pager->num_pages == 0)
        {
            char* root = pager->get_page(0);//获取第0页地址来初始化根节点
            leaf_node_initialize(root,{.is_root = true,.parent_pointer = INVALID_PAGE_NUM,.num_cells = 0});//新建库：第0页初始化为空叶子并设为根；后两个参数就是默认值，可简写为 {.is_root = true}
        }
    }

    ~Table()
    {
        //析构时循环调用 Pager 的 flush 落盘
        //@warning 遍历范围是"文件页数"而不是"缓存里实际有哪些页"，
        //         做完 LRU 淘汰后这里需要改成按缓存帧遍历
        for(uint32_t i = 0 ;i < pager->num_pages;++i)
        {
            pager->flush(i);
        }   
    }

    /**
     * @brief 供迭代器使用的begin()，指向整张表**第一个 cell**（即最左叶子的 0 号 cell）
     * @details 从根页出发不断取 child[0]，直到遇到叶子；该叶子的 0 号 cell 就是全表最小 key。
     *          - 根是叶子：直接返回 (root_page_num, 0)
     *          - 根是内部节点：逐层下潜，每层都取最左孩子，代价为树高 O(log n)
     * @note 不能偷懒写成 (root_page_num, 0)：根一旦分裂成内部节点，那个位置落在
     *       内部节点的第 0 条 cell 上（存的是分界键与子页号），不是数据行
     * @note 为什么取 child[0] 就是最小：cell[i].key 是该子树的最大 key，
     *       而子树之间按 key 升序排列，所以"最小"必然落在最左孩子的子树里
     * @warning 跨页尚未实现：本函数只保证"起点"正确；operator++ 走到本叶末尾后
     *          不会自动跳到下一个叶子，完整遍历还要配合"找下一个叶子"的逻辑
     * @pre 内部节点的 child[0] 必须是合法页号；空表时根就是叶子，天然满足
     * @return iterator 指向最左叶子 0 号 cell 的迭代器
     */
    iterator begin()
    {
        //从根页开始，逐层向下（迭代写法，避免递归爆栈）
        uint32_t page = root_page_num;
        while(true)
        {
            char* node = pager->get_page(page);

            //到达叶子：0 号 cell 就是全表最小 key 所在的位置
            if(read_node_type(node) == NodeType::LEAF)
            {
                return iterator(*this,page,0);
            }

            //内部节点：继续下潜到最左孩子的子树
            page = internal_node_read_child(node, 0);
        }
    }

    /**
     * @brief 供迭代器使用的end()，指向整张表最后一个 cell 之后的位置
     * @details 从根出发，内部节点反复取 right_child，直到遇到叶子；
     *          返回 (该叶子页号, num_cells)，即"最后一个 cell 的后一个位置"
     * @note 这个位置与 find() 在"k 大于全表最大值"时给出的插入位置**恰好相同**，
     *       所以 Statement 里 `pos != end()` 能正确短路掉 key()，不必加魔法值兜底。
     *       该性质依赖"没有删除 / 节点合并"：一旦实现 delete，num_cells 位置会
     *       出现在非最右叶子上，届时必须改用哨兵 INVALID_PAGE_NUM 表示 end()
     * @return iterator 
     */
    iterator end()
    {
        //从根页出发，沿 right_child 一路向下，直到遇到叶子
        //取这条链末端叶子的 num_cells 作为位置
        //因为num cells值代表数量，所以第num cells个cell的位置就是最后一个cell的后一个位置
        //举例：5个苹果，数量是5，编号为0、1、2、3、4，那么编号为‘数量’的位置就是最后一个位置的后一个

        uint32_t page = root_page_num;

        while(true)
        {
            char* node = pager->get_page(page);
            if(read_node_type(node) == NodeType::LEAF)
            {
                return iterator(*this,page,leaf_node_read_num_cells(node));
            }
            //内部节点：最大的一批 key 都在最右子树里，继续往下走
            page = internal_node_read_right_child(node);
        }
        
        
    }

    /**
     * @brief 使用key值在table中寻找对应的cell
     * @details 从根开始循环下降，对层数没有限制：
     *          - 叶子：用 leaf_node_find_idx 二分定位
     *          - 内部：用 internal_node_find_idx 定位，它返回的是"第一个 >= k"的
     *                  下标；idx == num_keys 说明 k 比该节点所有分界键都大，
     *                  走 right_child，否则走 child[idx]
     * @note 两个 find_idx 返回的都是"位置"而不是"是否命中"：返回的 cell_num
     *       可能等于叶子的 num_cells，表示"k 应插在末尾"。调用方必须自己比较
     *       key 才能判断是否命中（见 Statement::INSERT_func）
     * @todo 未命中时返回"插入位置"而不是 end()，语义上容易和迭代器终点混淆；
     *       后续可以拆成 locate() + Table::insert()，把查重和定位收进 Table
     * @param k 用于查找的key值
     * @return iterator 命中时指向该 cell，未命中时指向它应当插入的位置
     */
    iterator find(uint32_t k)
    {
        //使用迭代方法，逐层寻找cell位置
        uint32_t page_num = root_page_num;//从根开始
        while(true)
        {
            char* node = pager->get_page(page_num);
            
            //如果当前节点是leaf node，那么直接查找对应的cell位置并返回即可
            if(read_node_type(node) == NodeType::LEAF)
            {
                uint32_t cell_num = leaf_node_find_idx(node, k);
                return iterator(*this,page_num,cell_num);
            }

            //如果当前节点不是leaf
            //先用internal的find idx找到k对应的leaf node
            //如果是多层internal那么将child设为page num继续迭代逐层查找
            uint32_t cell_num = internal_node_find_idx(node, k);//找到k应该在的位置
            
            //如果找到的位置等于num keys
            //也就是大于所有的cell
            //那么应该在right child里
            //注意这里必须显式取 right_child，不能写成 read_child(node, cell_num)：
            //cell_num == num_keys 时那条 cell 越界，读到的是陈旧字节
            if(cell_num == internal_node_read_num_keys(node))
            {
                page_num = internal_node_read_right_child(node);
            }
            //如果在所有cell里定位到了k应该在的位置
            //那么下一个查询的page就是找到的这个cell对应的child页
            else
            {
                page_num = internal_node_read_child(node, cell_num);    
            }
        }
        //循环里每个分支都会 return，这里是不可达代码；
        //保留只是为了满足"非 void 函数必须有返回值"的编译检查
        throw std::runtime_error("Table::find(): Unknown Error!");

        
    }

    /**
     * @brief 打印整个表中的B+树，供 .btree 元命令使用
     * @details 非递归先序遍历（显式栈）：
     *          - 弹出栈顶节点后立即打印它（先序：父在子之前输出）
     *          - 若为内部节点，把它的孩子压回栈：先压 right_child，
     *            再按 child[n-1] → child[0] 的倒序压 cell 里的孩子，
     *            这样弹出顺序就是 child[0]、child[1]……right_child，即从左到右
     *          - 叶子不压任何东西，因此栈空即整棵树遍历结束
     * @param out 输出目标，可为 std::cout、文件流或字符串流
     * @note 叶子刻意比同层内部节点多缩进一级（视觉上让 cell 明细从属于叶子），
     *       所以两层树（根 + 叶）的输出会呈现三段缩进
     * @note 不设输出深度或行数上限，大库请把 out 重定向到文件
     */
    void btree_print(std::ostream& out)
    {
        //创建帧栈来用于遍历树
        std::vector<BTreePrintFrame> stack;
        
        //从根开始遍历
        stack.push_back({.height = 0 , .page = root_page_num});
        
        //当栈不为空的时候就说明树还没有遍历完
        while(!stack.empty())
        {
            //获取栈顶元素
            //对当前栈顶元素进行类型判断
            BTreePrintFrame stack_top = stack.back();
            char* node = pager->get_page(stack_top.page);

            //如果栈顶元素是leaf
            if(read_node_type(node) == NodeType::LEAF)
            {
                //先将栈顶元素推出
                //然后打印当前这个推出的元素
                stack.pop_back();
                //叶子刻意多缩进一级：让 cell 明细在视觉上从属于叶子节点。
                //同层内部节点用 stack_top.height，这里的 +1 不是笔误
                leaf_node_print(out, {.height = stack_top.height + 1, .page = stack_top.page});
            }

            //如果栈顶元素是internal
            else
            {
                //先将栈顶元素推出
                //然后打印当前这个推出的元素
                stack.pop_back();
                internal_node_print(out, stack_top);

                //因为是internal，当打印完栈顶元素并推出后
                //获取该内部节点的键数（也就是 cell 数）；孩子数 = 键数 + 1，right_child 单独处理
                //然后将此internal的孩子依次推进栈
                uint32_t num_childs = internal_node_read_num_keys(node);
                //先推右孩子
                //孩子的height值等于刚才栈顶元素的height+1
                stack.push_back({.height = stack_top.height + 1 ,.page = internal_node_read_right_child(node)});
                //然后自下向上将孩子推入栈
                for(int32_t i = num_childs - 1;i >= 0;--i)
                {
                    stack.push_back({.height = stack_top.height + 1 , .page = internal_node_read_child(node,i)});
                }    
            }
        }
        
    }
};

