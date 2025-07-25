// // /* Copyright (c) 2023 Renmin University of China
// // RMDB is licensed under Mulan PSL v2.
// // You can use this software according to the terms and conditions of the Mulan PSL v2.
// // You may obtain a copy of Mulan PSL v2 at:
// //         http://license.coscl.org.cn/MulanPSL2
// // THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
// // EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
// // MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
// // See the Mulan PSL v2 for more details. */

// #include "ix_index_handle.h"

// #include "ix_scan.h"

// /**
//  * @brief 在当前node中查找第一个>=target的key_idx
//  *
//  * @return key_idx，范围为[0,num_key)，如果返回的key_idx=num_key，则表示target大于最后一个key
//  * @note 返回key index（同时也是rid index），作为slot no
//  */
// int IxNodeHandle::lower_bound(const char *target) const {
//     // Todo:
//     // 查找当前节点中第一个大于等于target的key，并返回key的位置给上层
//     // 提示: 可以采用多种查找方式，如顺序遍历、二分查找等；使用ix_compare()函数进行比较
//     int low = 0;
//     int high = page_hdr->num_key - 1;
//     int result = page_hdr->num_key;

//     while (low <= high) {
//         int mid = low + (high - low) / 2;
//         int res = ix_compare(get_key(mid), target, file_hdr->col_types_, file_hdr->col_lens_);

//         if (res >= 0) {
//             result = mid;
//             high = mid - 1;
//         } else {
//             low = mid + 1;
//         }
//     }
//     return result;
// }

// /**
//  * @brief 在当前node中查找第一个>target的key_idx
//  *
//  * @return key_idx，范围为[1,num_key)，如果返回的key_idx=num_key，则表示target大于等于最后一个key
//  * @note 注意此处的范围从1开始
//  */
// int IxNodeHandle::upper_bound(const char *target) const {
//     // Todo:
//     // 查找当前节点中第一个大于target的key，并返回key的位置给上层
//     // 提示: 可以采用多种查找方式：顺序遍历、二分查找等；使用ix_compare()函数进行比较
//     int low = 1;
//     int high = page_hdr->num_key - 1;
//     int result = page_hdr->num_key;

//     while (low <= high) {
//         int mid = low + (high - low) / 2;
//         int res = ix_compare(get_key(mid), target, file_hdr->col_types_, file_hdr->col_lens_);

//         if (res > 0) {  
//             result = mid; 
//             high = mid - 1;   
//         } else {           
//             low = mid + 1;  
//         }
//     }
//     return result;
// }

// /**
//  * @brief 用于叶子结点根据key来查找该结点中的键值对
//  * 值value作为传出参数，函数返回是否查找成功
//  *
//  * @param key 目标key
//  * @param[out] value 传出参数，目标key对应的Rid
//  * @return 目标key是否存在
//  */
// bool IxNodeHandle::leaf_lookup(const char *key, Rid **value) {
//     // Todo:
//     // 1. 在叶子节点中获取目标key所在位置
//     // 2. 判断目标key是否存在
//     // 3. 如果存在，获取key对应的Rid，并赋值给传出参数value
//     // 提示：可以调用lower_bound()和get_rid()函数。
//     int idx = lower_bound(key);
//     if(key==nullptr)return false;
//     if (idx == page_hdr->num_key|| ix_compare(key,get_key(idx),file_hdr->col_types_,file_hdr->col_lens_)!=0) {
//         return false;
//     }
//     *value = get_rid(idx);
//     return true;
// }

// /**
//  * 用于内部结点（非叶子节点）查找目标key所在的孩子结点（子树）
//  * @param key 目标key
//  * @return page_id_t 目标key所在的孩子节点（子树）的存储页面编号
//  */
// page_id_t IxNodeHandle::internal_lookup(const char *key) {
//     // Todo:
//     // 1. 查找当前非叶子节点中目标key所在孩子节点（子树）的位置
//     // 2. 获取该孩子节点（子树）所在页面的编号
//     // 3. 返回页面编号
//     // 获取key的下一个位置，即子树的位置
//     int idx = upper_bound(key);
//     page_id_t id;
//     id = value_at(idx - 1);
//     return id;
// }

// /**
//  * @brief 在指定位置插入n个连续的键值对
//  * 将key的前n位插入到原来keys中的pos位置；将rid的前n位插入到原来rids中的pos位置
//  *
//  * @param pos 要插入键值对的位置
//  * @param (key, rid) 连续键值对的起始地址，也就是第一个键值对，可以通过(key, rid)来获取n个键值对
//  * @param n 键值对数量
//  * @note [0,pos)           [pos,num_key)
//  *                            key_slot
//  *                            /      \
//  *                           /        \
//  *       [0,pos)     [pos,pos+n)   [pos+n,num_key+n)
//  *                      key           key_slot
//  */
// void IxNodeHandle::insert_pairs(int pos, const char *key, const Rid *rid, int n) {
//     // Todo:
//     // 1. 判断pos的合法性
//     // 2. 通过key获取n个连续键值对的key值，并把n个key值插入到pos位置
//     // 3. 通过rid获取n个连续键值对的rid值，并把n个rid值插入到pos位置
//     // 4. 更新当前节点的键数量
//     if (pos < 0 || pos > get_size()) {
//         return;
//     }
//     int lastNumber = page_hdr->num_key - pos;
//     int len = file_hdr->col_tot_len_;
//     auto curKey = get_key(pos);
//     auto curRid = get_rid(pos);
//     memmove(get_key(pos + n), curKey, lastNumber * len);
//     memcpy(curKey, key, len * n);
//     memmove(get_rid(pos + n), curRid, lastNumber * sizeof(Rid));
//     memcpy(curRid, rid, sizeof(Rid) * n);
//     page_hdr->num_key += n;
// }

// /**
//  * @brief 用于在结点中插入单个键值对。
//  * 函数返回插入后的键值对数量
//  *
//  * @param (key, value) 要插入的键值对
//  * @return int 键值对数量
//  */
// int IxNodeHandle::insert(const char *key, const Rid &value) {
//     // Todo:
//     // 1. 查找要插入的键值对应该插入到当前节点的哪个位置
//     // 2. 如果key重复则不插入
//     // 3. 如果key不重复则插入键值对
//     // 4. 返回完成插入操作之后的键值对数量
//     // 感觉不太对，先打个标*******************************************************************
//     int idx = lower_bound(key);
//     if(idx == page_hdr->num_key){
//         insert_pair(idx, key, value);
//         return page_hdr->num_key;
//     }
//     int res = ix_compare(get_key(idx), key, file_hdr->col_types_, file_hdr->col_lens_);
//     if (res == 0) {
//         return page_hdr->num_key;
//     }
//     insert_pair(idx, key, value);
//     return page_hdr->num_key;
// }

// /**
//  * @brief 用于在结点中的指定位置删除单个键值对
//  *
//  * @param pos 要删除键值对的位置
//  */
// void IxNodeHandle::erase_pair(int pos) {
//     // Todo:
//     // 1. 删除该位置的key
//     // 2. 删除该位置的rid
//     // 3. 更新结点的键值对数量
//     if (pos < 0 || pos >= get_size()) {
//         return;
//     }
//     int lastNumber = page_hdr->num_key - 1 - pos;
//     int len = file_hdr->col_tot_len_;
//     memmove(get_key(pos), get_key(pos + 1), lastNumber * len);
//     memmove(get_rid(pos), get_rid(pos + 1), lastNumber * sizeof(Rid));
//     page_hdr->num_key -= 1;
// }

// /**
//  * @brief 用于在结点中删除指定key的键值对。函数返回删除后的键值对数量
//  *
//  * @param key 要删除的键值对key值
//  * @return 完成删除操作后的键值对数量
//  */
// int IxNodeHandle::remove(const char *key) {
//     // Todo:
//     // 1. 查找要删除键值对的位置
//     // 2. 如果要删除的键值对存在，删除键值对
//     // 3. 返回完成删除操作后的键值对数量
//     int idx = lower_bound(key);
//     if (idx == get_size()) return page_hdr->num_key;
//     auto lens = file_hdr->col_lens_;
//     if (ix_compare(key, get_key(idx), file_hdr->col_types_, lens) == 0) erase_pair(idx);
//     return page_hdr->num_key;
// }

// IxIndexHandle::IxIndexHandle(DiskManager *disk_manager, BufferPoolManager *buffer_pool_manager, int fd)
//     : disk_manager_(disk_manager), buffer_pool_manager_(buffer_pool_manager), fd_(fd) {
//     // init file_hdr_
//     disk_manager_->read_page(fd, IX_FILE_HDR_PAGE, (char *)&file_hdr_, sizeof(file_hdr_));
//     char *buf = new char[PAGE_SIZE];
//     memset(buf, 0, PAGE_SIZE);
//     disk_manager_->read_page(fd, IX_FILE_HDR_PAGE, buf, PAGE_SIZE);
//     file_hdr_ = new IxFileHdr();
//     file_hdr_->deserialize(buf);

//     // disk_manager管理的fd对应的文件中，设置从file_hdr_->num_pages开始分配page_no
//     int now_page_no = disk_manager_->get_fd2pageno(fd);
//     disk_manager_->set_fd2pageno(fd, now_page_no + 1);
// }

// /**
//  * @brief 用于查找指定键所在的叶子结点
//  * @param key 要查找的目标key值
//  * @param operation 查找到目标键值对后要进行的操作类型
//  * @param transaction 事务参数，如果不需要则默认传入nullptr
//  * @return [leaf node] and [root_is_latched] 返回目标叶子结点以及根结点是否加锁
//  * @note need to Unlatch and unpin the leaf node outside!
//  * 注意：用了FindLeafPage之后一定要unlatch叶结点，否则下次latch该结点会堵塞！
//  */
// std::pair<IxNodeHandle *, bool> IxIndexHandle::find_leaf_page(const char *key, Operation operation,
//                                                               Transaction *transaction, bool find_first) {
//     // Todo:
//     // 1. 获取根节点
//     // 2. 从根节点开始不断向下查找目标key
//     // 3. 找到包含该key值的叶子结点停止查找，并返回叶子节点
//     bool root_is_latch = true;
//     auto CurrentPageNumber = file_hdr_->root_page_;
//     auto CurrentNodeHandler = fetch_node(CurrentPageNumber);
//     while (!CurrentNodeHandler->is_leaf_page()) {
//         auto nextNodeNumber = CurrentNodeHandler->internal_lookup(key);
//         assert(nextNodeNumber != CurrentNodeHandler->get_page_no());
//         auto NextNodeHandler = fetch_node(nextNodeNumber);
//         buffer_pool_manager_->unpin_page(CurrentNodeHandler->get_page_id(), false);
//         delete CurrentNodeHandler;
//         CurrentNodeHandler = NextNodeHandler;
//     }
//     return std::make_pair(CurrentNodeHandler, root_is_latch);
// }

// /**
//  * @brief 用于查找指定键在叶子结点中的对应的值result
//  *
//  * @param key 查找的目标key值
//  * @param result 用于存放结果的容器
//  * @param transaction 事务指针
//  * @return bool 返回目标键值对是否存在
//  */
// bool IxIndexHandle::get_value(const char *key, std::vector<Rid> *result, Transaction *transaction) {
//     // Todo:
//     // 1. 获取目标key值所在的叶子结点
//     // 2. 在叶子节点中查找目标key值的位置，并读取key对应的rid
//     // 3. 把rid存入result参数中
//     // 提示：使用完buffer_pool提供的page之后，记得unpin page；记得处理并发的上锁
//     auto curLeafPage = find_leaf_page(key, Operation::FIND, transaction);
//     auto leafHandler = curLeafPage.first;
//     Rid *rid;
//     auto judge = leafHandler->leaf_lookup(key, &rid);
//     if (judge&&result!=nullptr) result->push_back(*rid);
//     buffer_pool_manager_->unpin_page(leafHandler->get_page_id(), false);
//     delete leafHandler;  // 释放IxNodeHandle对象
//     return judge;
// }

// /**
//  * @brief  将传入的一个node拆分(Split)成两个结点，在node的右边生成一个新结点new node
//  * @param node 需要拆分的结点
//  * @return 拆分得到的new_node
//  * @note need to unpin the new node outside
//  * 注意：本函数执行完毕后，原node和new node都需要在函数外面进行unpin
//  */
// IxNodeHandle *IxIndexHandle::split(IxNodeHandle *node) {
//     // Todo:
//     // 1. 将原结点的键值对平均分配，右半部分分裂为新的右兄弟结点
//     //    需要初始化新节点的page_hdr内容
//     // 2. 如果新的右兄弟结点是叶子结点，更新新旧节点的prev_leaf和next_leaf指针
//     //    为新节点分配键值对，更新旧节点的键值对数记录
//     // 3. 如果新的右兄弟结点不是叶子结点，更新该结点的所有孩子结点的父节点信息(使用IxIndexHandle::maintain_child())
//     auto nextNode = create_node();
//     int leftLength = node->get_size() / 2;
//     nextNode->page_hdr->is_leaf = node->page_hdr->is_leaf;
//     nextNode->page_hdr->parent = node->get_parent_page_no();
//     //不知这块语句的正确与否
//     nextNode->page_hdr->next_free_page_no = IX_NO_PAGE;
//     nextNode->insert_pairs(0, node->get_key(leftLength), node->get_rid(leftLength), node->get_size() - leftLength);
//     node->page_hdr->num_key = leftLength;
//     if (nextNode->is_leaf_page()) {
//         nextNode->page_hdr->next_leaf = node->get_next_leaf();
//         // 检查是否存在下一个叶子节点，避免访问无效页面
//         if (nextNode->get_next_leaf() != IX_NO_PAGE) {
//             auto nextLeaf = fetch_node(nextNode->get_next_leaf());
//             nextLeaf->page_hdr->prev_leaf = nextNode->get_page_no();
//             buffer_pool_manager_->unpin_page(nextLeaf->get_page_id(), true);
//             delete nextLeaf;  // 释放IxNodeHandle对象
//         }
//         node->page_hdr->next_leaf = nextNode->get_page_no();
//         nextNode->page_hdr->prev_leaf = node->get_page_no();
//     } else {
//         for (auto i = 0; i < nextNode->get_size(); i++) {
//             maintain_child(nextNode, i);
//         }
//     }
//     return nextNode;
// }

// /**
//  * @brief Insert key & value pair into internal page after split
//  * 拆分(Split)后，向上找到old_node的父结点
//  * 将new_node的第一个key插入到父结点，其位置在 父结点指向old_node的孩子指针 之后
//  * 如果插入后>=maxsize，则必须继续拆分父结点，然后在其父结点的父结点再插入，即需要递归
//  * 直到找到的old_node为根结点时，结束递归（此时将会新建一个根R，关键字为key，old_node和new_node为其孩子）
//  *
//  * @param (old_node, new_node) 原结点为old_node，old_node被分裂之后产生了新的右兄弟结点new_node
//  * @param key 要插入parent的key
//  * @note 一个结点插入了键值对之后需要分裂，分裂后左半部分的键值对保留在原结点，在参数中称为old_node，
//  * 右半部分的键值对分裂为新的右兄弟节点，在参数中称为new_node（参考Split函数来理解old_node和new_node）
//  * @note 本函数执行完毕后，new node和old node都需要在函数外面进行unpin
//  */
// void IxIndexHandle::insert_into_parent(IxNodeHandle *old_node, const char *key, IxNodeHandle *new_node,
//                                        Transaction *transaction) {
//     // Todo:
//     // 1. 分裂前的结点（原结点, old_node）是否为根结点，如果为根结点需要分配新的root
//     // 2. 获取原结点（old_node）的父亲结点
//     // 3. 获取key对应的rid，并将(key, rid)插入到父亲结点
//     // 4. 如果父亲结点仍需要继续分裂，则进行递归插入
//     // 提示：记得unpin page
//     if (old_node->is_root_page()) {
//         auto newRootNode = create_node();
//         newRootNode->page_hdr->is_leaf = false;
//         newRootNode->page_hdr->next_free_page_no = IX_NO_PAGE;
//         newRootNode->page_hdr->next_leaf = IX_NO_PAGE;
//         newRootNode->page_hdr->num_key = 0;
//         newRootNode->set_parent_page_no(INVALID_PAGE_ID);
//         newRootNode->page_hdr->prev_leaf = IX_NO_PAGE;
//         newRootNode->insert_pair(0, old_node->get_key(0), {old_node->get_page_no(), -1});
//         newRootNode->insert_pair(1, key, {new_node->get_page_no(), -1});
//         old_node->page_hdr->parent = newRootNode->get_page_no();
//         new_node->page_hdr->parent = newRootNode->get_page_no();
//         file_hdr_->root_page_ = newRootNode->get_page_no();
//         buffer_pool_manager_->unpin_page(newRootNode->get_page_id(), true);
//         delete newRootNode;  // 释放IxNodeHandle对象
//     } else {
//         auto newRootNode = fetch_node(old_node->page_hdr->parent);
//         newRootNode->insert_pair(newRootNode->find_child(old_node) + 1, key, {new_node->get_page_no(), -1});
//         if (newRootNode->get_size() == newRootNode->get_max_size()) {
//             auto newRootNodeNext = split(newRootNode);
//             insert_into_parent(newRootNode, newRootNodeNext->get_key(0), newRootNodeNext, transaction);
//             buffer_pool_manager_->unpin_page(newRootNodeNext->get_page_id(), true);
//             delete newRootNodeNext;  // 释放IxNodeHandle对象
//         }
//         buffer_pool_manager_->unpin_page(newRootNode->get_page_id(), true);
//         delete newRootNode;  // 释放IxNodeHandle对象
//     }
// }

// /**
//  * @brief 将指定键值对插入到B+树中
//  * @param (key, value) 要插入的键值对
//  * @param transaction 事务指针
//  * @return page_id_t 插入到的叶结点的page_no
//  */
// page_id_t IxIndexHandle::insert_entry(const char *key, const Rid &value, Transaction *transaction) {
//     // Todo:
//     // 1. 查找key值应该插入到哪个叶子节点
//     // 2. 在该叶子节点中插入键值对
//     // 3. 如果结点已满，分裂结点，并把新结点的相关信息插入父节点
//     // 提示：记得unpin page；若当前叶子节点是最右叶子节点，则需要更新file_hdr_.last_leaf；记得处理并发的上锁

//     auto leafNode = find_leaf_page(key, Operation::INSERT, transaction).first;
//     if (!leafNode) {
//         throw RMDBError();
//     }
//     bool judge = leafNode->get_size() != leafNode->insert(key, value);
//     maintain_parent(leafNode);
//     bool isFulled = leafNode->get_size() == leafNode->get_max_size();
//     page_id_t result_page_no = leafNode->get_page_no();
//     if (judge) {
//         if (isFulled) {
//             auto rightNode = split(leafNode);
            
//             if (file_hdr_->last_leaf_ == leafNode->get_page_no()) file_hdr_->last_leaf_ = rightNode->get_page_no();
           
//             insert_into_parent(leafNode, rightNode->get_key(0), rightNode, transaction);
//             buffer_pool_manager_->unpin_page(rightNode->get_page_id(), true);
//             delete rightNode;  // 释放IxNodeHandle对象
//         }
//     }
//     buffer_pool_manager_->unpin_page(leafNode->get_page_id(), true);
//     delete leafNode;  // 释放IxNodeHandle对象
//     return result_page_no;
// }

// /**
//  * @brief 用于删除B+树中含有指定key的键值对
//  * @param key 要删除的key值
//  * @param transaction 事务指针
//  */
// bool IxIndexHandle::delete_entry(const char *key, Transaction *transaction) {
//     auto [leaf, root_locked] = find_leaf_page(key, Operation::DELETE, transaction);
//     int old_size = leaf->get_size();
//     bool removed = leaf->remove(key)!=old_size;
//     if (removed) {
//         coalesce_or_redistribute(leaf, transaction, &root_locked);
//         buffer_pool_manager_->unpin_page(leaf->get_page_id(), true);
//         delete leaf;  // 释放IxNodeHandle对象
//         return true;
//     }
//     buffer_pool_manager_->unpin_page(leaf->get_page_id(), false);
//     delete leaf;  // 释放IxNodeHandle对象
//     return false;
// }

// /**
//  * @brief 用于处理合并和重分配的逻辑，用于删除键值对后调用
//  *
//  * @param node 执行完删除操作的结点
//  * @param transaction 事务指针
//  * @param root_is_latched 传出参数：根节点是否上锁，用于并发操作
//  * @return 是否需要删除结点
//  * @note User needs to first find the sibling of input page.
//  * If sibling's size + input page's size >= 2 * page's minsize, then redistribute.
//  * Otherwise, merge(Coalesce).
//  */
// bool IxIndexHandle::coalesce_or_redistribute(IxNodeHandle *node, Transaction *transaction, bool *root_is_latched) {
//     // Todo:
//     // 1. 判断node结点是否为根节点
//     //    1.1 如果是根节点，需要调用AdjustRoot() 函数来进行处理，返回根节点是否需要被删除
//     //    1.2 如果不是根节点，并且不需要执行合并或重分配操作，则直接返回false，否则执行2
//     // 2. 获取node结点的父亲结点
//     // 3. 寻找node结点的兄弟结点（优先选取前驱结点）
//     // 4. 如果node结点和兄弟结点的键值对数量之和，能够支撑两个B+树结点（即node.size+neighbor.size >=
//     // NodeMinSize*2)，则只需要重新分配键值对（调用Redistribute函数）
//     // 5. 如果不满足上述条件，则需要合并两个结点，将右边的结点合并到左边的结点（调用Coalesce函数）
//     if (node->is_root_page()) return adjust_root(node);
//     if (node->get_size() >= node->get_min_size()) {
//         maintain_parent(node);
//         return false;
//     }
//     auto parentNode = fetch_node(node->get_parent_page_no());
//     auto nodeIdx = parentNode->find_child(node);
//     auto nextNode = nodeIdx ? fetch_node(parentNode->value_at(nodeIdx - 1)) : fetch_node(parentNode->value_at(nodeIdx + 1));
//     if ((node->get_size() + nextNode->get_size()) >= 2 * (node->get_min_size())) {
//         redistribute(nextNode, node, parentNode, nodeIdx);
//         buffer_pool_manager_->unpin_page(parentNode->get_page_id(), true);
//         buffer_pool_manager_->unpin_page(nextNode->get_page_id(), true);
//         delete parentNode;  // 释放IxNodeHandle对象
//         delete nextNode;   // 释放IxNodeHandle对象
//         return false;
//     } else {
//         coalesce(&nextNode, &node, &parentNode, nodeIdx, transaction, root_is_latched);
//         buffer_pool_manager_->unpin_page(parentNode->get_page_id(), true);
//         buffer_pool_manager_->unpin_page(nextNode->get_page_id(), true);
//         delete parentNode;  // 释放IxNodeHandle对象
//         delete nextNode;   // 释放IxNodeHandle对象
//     }
//     return true;
// }

// /**
//  * @brief 用于当根结点被删除了一个键值对之后的处理
//  * @param old_root_node 原根节点
//  * @return bool 根结点是否需要被删除
//  * @note size of root page can be less than min size and this method is only called within coalesce_or_redistribute()
//  */
// bool IxIndexHandle::adjust_root(IxNodeHandle *old_root_node) {
//     // Todo:
//     // 1. 如果old_root_node是内部结点，并且大小为1，则直接把它的孩子更新成新的根结点
//     // 2. 如果old_root_node是叶结点，且大小为0，则直接更新root page
//     // 3. 除了上述两种情况，不需要进行操作
//     if (!old_root_node->is_leaf_page() && old_root_node->get_size() == 1) {
//         auto immediateNode = fetch_node(old_root_node->value_at(0));
//         immediateNode->set_parent_page_no(IX_NO_PAGE);
//         update_root_page_no(immediateNode->get_page_no());
//         release_node_handle(*old_root_node);
//         buffer_pool_manager_->unpin_page(immediateNode->get_page_id(), true);
//         delete immediateNode;  // 释放IxNodeHandle对象
//         return true;
//     } else if (old_root_node->is_leaf_page() && old_root_node->get_size() == 0) {
//         release_node_handle(*old_root_node);
//         file_hdr_->root_page_ = IX_NO_PAGE;
//         return true;
//     }
//     return false;
// }

// /**
//  * @brief 重新分配node和兄弟结点neighbor_node的键值对
//  * Redistribute key & value pairs from one page to its sibling page. If index == 0, move sibling page's first key
//  * & value pair into end of input "node", otherwise move sibling page's last key & value pair into head of input "node".
//  *
//  * @param neighbor_node sibling page of input "node"
//  * @param node input from method coalesceOrRedistribute()
//  * @param parent the parent of "node" and "neighbor_node"
//  * @param index node在parent中的rid_idx
//  * @note node是之前刚被删除过一个key的结点
//  * index=0，则neighbor是node后继结点，表示：node(left)      neighbor(right)
//  * index>0，则neighbor是node前驱结点，表示：neighbor(left)  node(right)
//  * 注意更新parent结点的相关kv对
//  */
// void IxIndexHandle::redistribute(IxNodeHandle *neighbor_node, IxNodeHandle *node, IxNodeHandle *parent, int index) {
//     // Todo:
//     // 1. 通过index判断neighbor_node是否为node的前驱结点
//     // 2. 从neighbor_node中移动一个键值对到node结点中
//     // 3. 更新父节点中的相关信息，并且修改移动键值对对应孩字结点的父结点信息（maintain_child函数）
//     // 注意：neighbor_node的位置不同，需要移动的键值对不同，需要分类讨论
//     auto positionId = neighbor_node->get_size();
//     if (index) {
//         positionId = positionId - 1;
//         node->insert_pair(0, neighbor_node->get_key(positionId), *(neighbor_node->get_rid(positionId)));
//         neighbor_node->erase_pair(positionId);
//         maintain_child(node, 0);
//         maintain_parent(node);
//     } else {
//         node->insert_pair(node->get_size(), neighbor_node->get_key(0), *(neighbor_node->get_rid(0)));
//         neighbor_node->erase_pair(0);
//         maintain_child(node, node->get_size() - 1);
//         maintain_parent(neighbor_node);
//     }
// }

// /**
//  * @brief 合并(Coalesce)函数是将node和其直接前驱进行合并，也就是和它左边的neighbor_node进行合并；
//  * 假设node一定在右边。如果上层传入的index=0，说明node在左边，那么交换node和neighbor_node，保证node在右边；合并到左结点，实际上就是删除了右结点；
//  * Move all the key & value pairs from one page to its sibling page, and notify buffer pool manager to delete this page.
//  * Parent page must be adjusted to take info of deletion into account. Remember to deal with coalesce or redistribute
//  * recursively if necessary.
//  *
//  * @param neighbor_node sibling page of input "node" (neighbor_node是node的前结点)
//  * @param node input from method coalesceOrRedistribute() (node结点是需要被删除的)
//  * @param parent parent page of input "node"
//  * @param index node在parent中的rid_idx
//  * @return true means parent node should be deleted, false means no deletion happend
//  * @note Assume that *neighbor_node is the left sibling of *node (neighbor -> node)
//  */
// bool IxIndexHandle::coalesce(IxNodeHandle **neighbor_node, IxNodeHandle **node, IxNodeHandle **parent, int index,
//                              Transaction *transaction, bool *root_is_latched) {
//     // Todo:
//     // 1. 用index判断neighbor_node是否为node的前驱结点，若不是则交换两个结点，让neighbor_node作为左结点，node作为右结点
//     // 2. 把node结点的键值对移动到neighbor_node中，并更新node结点孩子结点的父节点信息（调用maintain_child函数）
//     // 3. 释放和删除node结点，并删除parent中node结点的信息，返回parent是否需要被删除
//     // 提示：如果是叶子结点且为最右叶子结点，需要更新file_hdr_.last_leaf
//     if (index == 0) {
//         std::swap(node, neighbor_node);
//         index++;
//     }
//     auto neighborNode = (*neighbor_node);
//     auto Node = (*node);
//     auto startLength = neighborNode->get_size();
//     neighborNode->insert_pairs(startLength, Node->get_key(0), Node->get_rid(0), Node->get_size());
//     auto nextLength = neighborNode->get_size();
//     for (auto i = startLength; i < nextLength; i++) {
//         maintain_child(neighborNode, i);
//     }
//     if (Node->is_leaf_page() && file_hdr_->last_leaf_ == Node->get_page_no()) {
//         file_hdr_->last_leaf_ = neighborNode->get_page_no();
//     }
//     // 如果删除的是第一个叶子节点，需要更新first_leaf_
//     if (Node->is_leaf_page() && file_hdr_->first_leaf_ == Node->get_page_no()) {
//         file_hdr_->first_leaf_ = neighborNode->get_page_no();
//     }
//     (*parent)->erase_pair(index);
//     if(Node->is_leaf_page())
//     erase_leaf(Node);
//     release_node_handle(*Node);
//     return coalesce_or_redistribute(*parent, transaction,root_is_latched);
// }

// /**
//  * @brief 这里把iid转换成了rid，即iid的slot_no作为node的rid_idx(key_idx)
//  * node其实就是把slot_no作为键值对数组的下标
//  * 换而言之，每个iid对应的索引槽存了一对(key,rid)，指向了(要建立索引的属性首地址,插入/删除记录的位置)
//  *
//  * @param iid
//  * @return Rid
//  * @note iid和rid存的不是一个东西，rid是上层传过来的记录位置，iid是索引内部生成的索引槽位置
//  */
// Rid IxIndexHandle::get_rid(const Iid &iid) const {
//     IxNodeHandle *node = fetch_node(iid.page_no);
//     if (iid.slot_no >= node->get_size()) {
//         buffer_pool_manager_->unpin_page(node->get_page_id(), false);
//         delete node;  // 释放IxNodeHandle对象
//         throw IndexEntryNotFoundError();
//     }
//     Rid result = *node->get_rid(iid.slot_no);
//     buffer_pool_manager_->unpin_page(node->get_page_id(), false);  // unpin it!
//     delete node;  // 释放IxNodeHandle对象
//     return result;
// }

// /**
//  * @brief FindLeafPage + lower_bound
//  *
//  * @param key
//  * @return Iid
//  * @note 上层传入的key本来是int类型，通过(const char *)&key进行了转换
//  * 可用*(int *)key转换回去
//  */
// Iid IxIndexHandle::lower_bound(const char *key) {
//     auto page = find_leaf_page(key, Operation::FIND, nullptr).first;
//     if (!page) {
//         return Iid{-1, -1};
//     }
//     Iid result;
//     const int idx = page->lower_bound(key);
//     if (idx == page->get_size() && page->get_page_no() != file_hdr_->last_leaf_) {
//         result.page_no = page->get_next_leaf();
//         result.slot_no = 0;
//     } else {
//         result.page_no = page->get_page_no();
//         result.slot_no = idx;
//     }
//     buffer_pool_manager_->unpin_page(page->get_page_id(), false);
//     delete page;  // 释放IxNodeHandle对象
//     return result;
// }

// /**
//  * @brief FindLeafPage + upper_bound
//  *
//  * @param key
//  * @return Iid
//  */
// Iid IxIndexHandle::upper_bound(const char *key) {
//     auto page = find_leaf_page(key, Operation::FIND, nullptr).first;
//     if (!page) {
//         return Iid{-1, -1};
//     }
//     Iid result;
//     const int idx = page->upper_bound(key);
//     if (idx == page->get_size() && page->get_page_no() != file_hdr_->last_leaf_) {
//         result.page_no = page->get_next_leaf();
//         result.slot_no = 0;
//     } else {
//         result.page_no = page->get_page_no();
//         result.slot_no = idx;
//     }
//     buffer_pool_manager_->unpin_page(page->get_page_id(), false);
//     delete page;  // 释放IxNodeHandle对象
//     return result;
// }

// /**
//  * @brief 指向最后一个叶子的最后一个结点的后一个
//  * 用处在于可以作为IxScan的最后一个
//  *
//  * @return Iid
//  */
// Iid IxIndexHandle::leaf_end() const {
//     IxNodeHandle *node = fetch_node(file_hdr_->last_leaf_);
//     Iid iid = {.page_no = file_hdr_->last_leaf_, .slot_no = node->get_size()};
//     buffer_pool_manager_->unpin_page(node->get_page_id(), false);  // unpin it!
//     delete node;  // 释放IxNodeHandle对象
//     return iid;
// }

// /**
//  * @brief 指向第一个叶子的第一个结点
//  * 用处在于可以作为IxScan的第一个
//  *
//  * @return Iid
//  */
// Iid IxIndexHandle::leaf_begin() const {
//     Iid iid = {.page_no = file_hdr_->first_leaf_, .slot_no = 0};
//     return iid;
// }

// /**
//  * @brief 获取一个指定结点
//  *
//  * @param page_no
//  * @return IxNodeHandle*
//  * @note pin the page, remember to unpin it outside!
//  */
// IxNodeHandle *IxIndexHandle::fetch_node(int page_no) const {
//     Page *page = buffer_pool_manager_->fetch_page(PageId{fd_, page_no});
//     IxNodeHandle *node = new IxNodeHandle(file_hdr_, page);

//     return node;
// }

// /**
//  * @brief 创建一个新结点
//  *
//  * @return IxNodeHandle*
//  * @note pin the page, remember to unpin it outside!
//  * 注意：对于Index的处理是，删除某个页面后，认为该被删除的页面是free_page
//  * 而first_free_page实际上就是最新被删除的页面，初始为IX_NO_PAGE
//  * 在最开始插入时，一直是create node，那么first_page_no一直没变，一直是IX_NO_PAGE
//  * 与Record的处理不同，Record将未插入满的记录页认为是free_page
//  */
// IxNodeHandle *IxIndexHandle::create_node() {
//     IxNodeHandle *node;
//     file_hdr_->num_pages_++;

//     PageId new_page_id = {.fd = fd_, .page_no = INVALID_PAGE_ID};
//     // 从3开始分配page_no，第一次分配之后，new_page_id.page_no=3，file_hdr_.num_pages=4
//     Page *page = buffer_pool_manager_->new_page(&new_page_id);
//     node = new IxNodeHandle(file_hdr_, page);
//     return node;
// }

// /**
//  * @brief 从node开始更新其父节点的第一个key，一直向上更新直到根节点
//  *
//  * @param node
//  */
// void IxIndexHandle::maintain_parent(IxNodeHandle *node) {
//     IxNodeHandle *curr = node;
//     while (curr->get_parent_page_no() != IX_NO_PAGE) {
//         // Load its parent
//         IxNodeHandle *parent = fetch_node(curr->get_parent_page_no());
//         int rank = parent->find_child(curr);
//         char *parent_key = parent->get_key(rank);
//         char *child_first_key = curr->get_key(0);
//         if (memcmp(parent_key, child_first_key, file_hdr_->col_tot_len_) == 0) {
//             assert(buffer_pool_manager_->unpin_page(parent->get_page_id(), true));
//             delete parent;  // 释放IxNodeHandle对象
//             break;
//         }
//         memcpy(parent_key, child_first_key, file_hdr_->col_tot_len_);  // 修改了parent node
//         // 如果curr不是原始的node，需要删除它
//         if (curr != node) {
//             delete curr;
//         }
//         curr = parent;

//         assert(buffer_pool_manager_->unpin_page(parent->get_page_id(), true));
//     }
//     // 如果循环结束时curr不是原始的node，需要删除它
//     if (curr != node) {
//         delete curr;
//     }
// }

// /**
//  * @brief 要删除leaf之前调用此函数，更新leaf前驱结点的next指针和后继结点的prev指针
//  *
//  * @param leaf 要删除的leaf
//  */
// void IxIndexHandle::erase_leaf(IxNodeHandle *leaf) {
//     assert(leaf->is_leaf_page());

//     // 检查前驱节点是否存在
//     if (leaf->get_prev_leaf() != IX_NO_PAGE) {
//         IxNodeHandle *prev = fetch_node(leaf->get_prev_leaf());
//         prev->set_next_leaf(leaf->get_next_leaf());
//         buffer_pool_manager_->unpin_page(prev->get_page_id(), true);
//         delete prev;  // 释放IxNodeHandle对象
//     }

//     // 检查后继节点是否存在
//     if (leaf->get_next_leaf() != IX_NO_PAGE) {
//         IxNodeHandle *next = fetch_node(leaf->get_next_leaf());
//         next->set_prev_leaf(leaf->get_prev_leaf());  // 注意此处是SetPrevLeaf()
//         buffer_pool_manager_->unpin_page(next->get_page_id(), true);
//         delete next;  // 释放IxNodeHandle对象
//     }
// }

// /**
//  * @brief 删除node时，更新file_hdr_.num_pages
//  *
//  * @param node
//  */
// void IxIndexHandle::release_node_handle(IxNodeHandle &node) {
//     file_hdr_->num_pages_--;
// }

// /**
//  * @brief 将node的第child_idx个孩子结点的父节点置为node
//  */
// void IxIndexHandle::maintain_child(IxNodeHandle *node, int child_idx) {
//     if (!node->is_leaf_page()) {
//         //  Current node is inner node, load its child and set its parent to current node
//         int child_page_no = node->value_at(child_idx);
//         IxNodeHandle *child = fetch_node(child_page_no);
//         child->set_parent_page_no(node->get_page_no());
//         buffer_pool_manager_->unpin_page(child->get_page_id(), true);
//         delete child;  // 释放IxNodeHandle对象
//     }
// }
/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */
#include <algorithm>

#include "ix_index_handle.h"

#include "ix_scan.h"


/**
 * @brief 在当前node中查找第一个>=target的key_idx
 *
 * @return key_idx，范围为[0,num_key)，如果返回的key_idx=num_key，则表示target大于最后一个key
 * @note 返回key index（同时也是rid index），作为slot no
 */
int IxNodeHandle::lower_bound(const char *target) const {
    int left = 0, right = page_hdr->num_key;

    while (left < right) {
        int mid = left + (right - left) / 2;
        char *key_addr = get_key(mid);
        if (ix_compare(target, key_addr, file_hdr->col_types_, file_hdr->col_lens_) <= 0) {
            right = mid;
        } else {
            left = mid + 1;
        }
    }

    return left;
}

/**
 * @brief 在当前node中查找第一个>target的key_idx
 *
 * @return key_idx，范围为[1,num_key]，如果返回的key_idx=num_key，则表示target大于等于最后一个key
 * @note 注意此处的范围从1开始
 */
int IxNodeHandle::upper_bound(const char *target) const {
    int left = 1, right = page_hdr->num_key;

    while (left < right) {
        int mid = left + (right - left) / 2;
        char *key_addr = get_key(mid);
        if (ix_compare(target, key_addr, file_hdr->col_types_, file_hdr->col_lens_) < 0) {
            right = mid;
        } else {
            left = mid + 1;
        }
    }

    return left;
}

/**
 * @brief 用于叶子结点根据key来查找该结点中的键值对
 * 值value作为传出参数，函数返回是否查找成功
 *
 * @param key 目标key
 * @param[out] value 传出参数，目标key对应的Rid
 * @return 目标key是否存在
 */
bool IxNodeHandle::leaf_lookup(const char *key, Rid **value) {
    int key_idx = lower_bound(key);
    char *key_addr = get_key(key_idx);
    if (key == nullptr || std::strcmp(key_addr, key) != 0) {
        return false;
    }
    if (ix_compare(key_addr, key, file_hdr->col_types_, file_hdr->col_lens_) == 0 && key_idx != page_hdr->num_key) {
        *value = get_rid(key_idx);
        return true;
    } else {
        return false;
    }
}

/**
 * 用于内部结点（非叶子节点）查找目标key所在的孩子结点（子树）
 * @param key 目标key
 * @return page_id_t 目标key所在的孩子节点（子树）的存储页面编号
 */
page_id_t IxNodeHandle::internal_lookup(const char *key) {
    int key_idx = upper_bound(key) - 1;
    page_id_t page_no = value_at(key_idx);

    return page_no;
}

/**
 * @brief 在指定位置插入n个连续的键值对
 * 将key的前n位插入到原来keys中的pos位置；将rid的前n位插入到原来rids中的pos位置
 *
 * @param pos 要插入键值对的位置
 * @param (key, rid) 连续键值对的起始地址，也就是第一个键值对，可以通过(key, rid)来获取n个键值对
 * @param n 键值对数量
 * @note [0,pos)           [pos,num_key)
 *                            key_slot
 *                            /      \
 *                           /        \
 *       [0,pos)     [pos,pos+n)   [pos+n,num_key+n)
 *                      key           key_slot
 */
void IxNodeHandle::insert_pairs(int pos, const char *key, const Rid *rid, int n) {
    int num = page_hdr->num_key - pos;
    int key_len = file_hdr->col_tot_len_;
    int r_len = sizeof(Rid);
    char *begin_key = get_key(pos);
    memmove(begin_key + n * key_len, begin_key, num * key_len);
    memcpy(begin_key, key, n * key_len);
    Rid *begin_rid = get_rid(pos);
    memmove(begin_rid + n, begin_rid, num * r_len);
    memcpy(begin_rid, rid, n * r_len);
    set_size(get_size() + n);
}

/**
 * @brief 用于在结点中插入单个键值对。
 * 函数返回插入后的键值对数量
 *
 * @param (key, value) 要插入的键值对
 * @return int 键值对数量
 */
int IxNodeHandle::insert(const char *key, const Rid &value) {
    int pos = lower_bound(key);
    int flag = ix_compare(get_key(pos), key, file_hdr->col_types_, file_hdr->col_lens_);

    if (pos == get_size() || flag > 0) {
        insert_pair(pos, key, value);
    }

    return get_size();
}

/**
 * @brief 用于在结点中的指定位置删除单个键值对
 *
 * @param pos 要删除键值对的位置
 */
void IxNodeHandle::erase_pair(int pos) {
    int num = get_size() - 1 - pos;
    int key_len = file_hdr->col_tot_len_;
    char *key = get_key(pos);
    memmove(key, key + key_len, num * key_len);
    int rid_len = sizeof(Rid);
    Rid *rid = get_rid(pos);
    char *rid_char_ptr = reinterpret_cast<char *>(rid);
    memmove(rid_char_ptr, rid_char_ptr + rid_len, num * rid_len);
    page_hdr->num_key--;
}

/**
 * @brief 用于在结点中删除指定key的键值对。函数返回删除后的键值对数量
 *
 * @param key 要删除的键值对key值
 * @return 完成删除操作后的键值对数量
 */
int IxNodeHandle::remove(const char *key) {
    int key_idx = lower_bound(key);

    if (key_idx != page_hdr->num_key &&
        (ix_compare(get_key(key_idx), key, file_hdr->col_types_, file_hdr->col_lens_) == 0)) {
        erase_pair(key_idx);
    }

    return page_hdr->num_key;
}

IxIndexHandle::IxIndexHandle(DiskManager *disk_manager, BufferPoolManager *buffer_pool_manager, int fd)
    : disk_manager_(disk_manager), buffer_pool_manager_(buffer_pool_manager), fd_(fd) {
    disk_manager_->read_page(fd, IX_FILE_HDR_PAGE, (char *) &file_hdr_, sizeof(file_hdr_));
    char buf[PAGE_SIZE];
    memset(buf, 0, PAGE_SIZE);

    disk_manager_->read_page(fd, IX_FILE_HDR_PAGE, buf, PAGE_SIZE);
    file_hdr_ = new IxFileHdr();
    file_hdr_->deserialize(buf);
    int now_page_no = disk_manager_->get_fd2pageno(fd);

    disk_manager_->set_fd2pageno(fd, now_page_no + 1);
}

IxIndexHandle::~IxIndexHandle() {
    delete file_hdr_;
}

/**
 * @brief 用于查找指定键所在的叶子结点
 * @param key 要查找的目标key值
 * @param operation 查找到目标键值对后要进行的操作类型
 * @param transaction 事务参数，如果不需要则默认传入nullptr
 * @return [leaf node] and [root_is_latched] 返回目标叶子结点以及根结点是否加锁
 * @note need to Unlatch and unpin the leaf node outside!
 * 注意：用了FindLeafPage之后一定要unlatch叶结点，否则下次latch该结点会堵塞！
 */
std::pair<IxNodeHandle *, bool> IxIndexHandle::find_leaf_page(const char *key, Operation operation,
                                                              Transaction *transaction, bool find_first) {
    bool root_is_latch = true;
    IxNodeHandle *root_node_hdl = fetch_node(file_hdr_->root_page_);
    IxNodeHandle *cur_node_hdl = root_node_hdl;

    while (!cur_node_hdl->is_leaf_page()) {
        page_id_t child_page_no;
        child_page_no = cur_node_hdl->internal_lookup(key);
        assert(child_page_no != cur_node_hdl->get_page_no());
        auto child_node_hdl = fetch_node(child_page_no);
        buffer_pool_manager_->unpin_page(cur_node_hdl->get_page_id(), false);
        delete cur_node_hdl;
        cur_node_hdl = child_node_hdl;
    }

    return std::make_pair(cur_node_hdl, root_is_latch);
}

/**
 * @brief 用于查找指定键在叶子结点中的对应的值result
 *
 * @param key 查找的目标key值
 * @param result 用于存放结果的容器
 * @param transaction 事务指针
 * @return bool 返回目标键值对是否存在
 */
bool IxIndexHandle::get_value(const char *key, std::vector<Rid> *result, Transaction *transaction) {
    auto leaf_pair = find_leaf_page(key, Operation::FIND, transaction);
    auto leaf_node_hdl = leaf_pair.first;
    Rid *value;

    if (!leaf_node_hdl->leaf_lookup(key, &value)) {
        buffer_pool_manager_->unpin_page(leaf_node_hdl->get_page_id(), false);
        delete leaf_node_hdl;
        return false;
    }
    buffer_pool_manager_->unpin_page(leaf_node_hdl->get_page_id(), false);

    if (result != nullptr) {
        result->push_back(*value);
    }
    delete leaf_node_hdl;

    return true;
}

/**
 * @brief  将传入的一个node拆分(Split)成两个结点，在node的右边生成一个新结点new node
 * @param node 需要拆分的结点
 * @return 拆分得到的new_node
 * @note need to unpin the new node outside
 * 注意：本函数执行完毕后，原node和new node都需要在函数外面进行unpin
 */
IxNodeHandle *IxIndexHandle::split(IxNodeHandle *node) {
    IxNodeHandle *new_node = create_node();
    new_node->page_hdr->num_key = 0;
    new_node->page_hdr->is_leaf = node->page_hdr->is_leaf;
    new_node->page_hdr->parent = node->get_parent_page_no();
    new_node->page_hdr->next_free_page_no = IX_NO_PAGE;

    if (new_node->is_leaf_page()) {
        new_node->page_hdr->prev_leaf = node->get_page_no();
        new_node->page_hdr->next_leaf = node->get_next_leaf();
        node->page_hdr->next_leaf = new_node->get_page_no();
        IxNodeHandle *next_node = fetch_node(new_node->page_hdr->next_leaf);
        next_node->page_hdr->prev_leaf = new_node->get_page_no();
        buffer_pool_manager_->unpin_page(next_node->get_page_id(), true);
        delete next_node;
    }

    int pos = node->page_hdr->num_key / 2;
    int num = node->get_size() - pos;
    new_node->insert_pairs(0, node->get_key(pos), node->get_rid(pos), num);
    node->page_hdr->num_key = pos;

    for (int i = 0; i < num; i++) {
        maintain_child(new_node, i);
    }
    return new_node;
}

/**
 * @brief Insert key & value pair into internal page after split
 * 拆分(Split)后，向上找到old_node的父结点
 * 将new_node的第一个key插入到父结点，其位置在 父结点指向old_node的孩子指针 之后
 * 如果插入后>=maxsize，则必须继续拆分父结点，然后在其父结点的父结点再插入，即需要递归
 * 直到找到的old_node为根结点时，结束递归（此时将会新建一个根R，关键字为key，old_node和new_node为其孩子）
 *
 * @param (old_node, new_node) 原结点为old_node，old_node被分裂之后产生了新的右兄弟结点new_node
 * @param key 要插入parent的key
 * @note 一个结点插入了键值对之后需要分裂，分裂后左半部分的键值对保留在原结点，在参数中称为old_node，
 * 右半部分的键值对分裂为新的右兄弟节点，在参数中称为new_node（参考Split函数来理解old_node和new_node）
 * @note 本函数执行完毕后，new node和old node都需要在函数外面进行unpin
 */
void IxIndexHandle::insert_into_parent(IxNodeHandle *old_node, const char *key, IxNodeHandle *new_node,
                                       Transaction *transaction) {
    if (old_node->is_root_page()) {
        IxNodeHandle *new_root = create_node();
        new_root->page_hdr->num_key = 0;
        new_root->page_hdr->is_leaf = false;
        new_root->page_hdr->parent = INVALID_PAGE_ID;
        new_root->page_hdr->next_free_page_no = IX_NO_PAGE;
        new_root->page_hdr->prev_leaf = IX_NO_PAGE;
        new_root->page_hdr->next_leaf = IX_NO_PAGE;
        new_root->insert_pair(0, old_node->get_key(0), {old_node->get_page_no(), -1});
        new_root->insert_pair(1, key, {new_node->get_page_no(), -1});

        int new_root_page = new_root->get_page_no();
        file_hdr_->root_page_ = new_root_page;
        new_node->page_hdr->parent = new_root_page;
        old_node->page_hdr->parent = new_root_page;
        buffer_pool_manager_->unpin_page(new_root->get_page_id(), true);

        delete new_root;
    } else {
        IxNodeHandle *parent_node = fetch_node(old_node->get_parent_page_no());
        int rid_idx = parent_node->find_child(old_node);
        parent_node->insert_pair(rid_idx + 1, key, {new_node->get_page_id().page_no, -1});

        if (parent_node->get_size() == parent_node->get_max_size()) {
            IxNodeHandle *new_parent = split(parent_node);
            insert_into_parent(parent_node, new_parent->get_key(0), new_parent, transaction);
            buffer_pool_manager_->unpin_page(new_parent->get_page_id(), true);
            delete new_parent;
        }

        buffer_pool_manager_->unpin_page(parent_node->get_page_id(), true);

        delete parent_node;
    }
}

/**
 * @brief 将指定键值对插入到B+树中
 * @param (key, value) 要插入的键值对
 * @param transaction 事务指针
 * @return page_id_t 插入到的叶结点的page_no
 */
page_id_t IxIndexHandle::insert_entry(const char *key, const Rid &value, Transaction *transaction) {
    auto entry = find_leaf_page(key, Operation::INSERT, transaction);
    IxNodeHandle *leaf = entry.first;
    if (!entry.first) {
        buffer_pool_manager_->unpin_page(leaf->get_page_id(), false);
        delete leaf;
        throw IndexEntryNotFoundError();
    }

    int cur_size = leaf->get_size();
    leaf->insert(key, value);
    maintain_parent(leaf);

    if (leaf->get_size() == cur_size) {
        buffer_pool_manager_->unpin_page(leaf->get_page_id(), false);
        delete leaf;
        throw InternalError("Non-unique index!");
    }

    if (leaf->get_size() == leaf->get_max_size()) {
        IxNodeHandle *new_node = split(leaf);
        if (leaf->get_page_no() == file_hdr_->last_leaf_) {
            file_hdr_->last_leaf_ = new_node->get_page_no();
        }
        insert_into_parent(leaf, new_node->get_key(0), new_node, transaction);
        buffer_pool_manager_->unpin_page(new_node->get_page_id(), true);
        delete new_node;
    }

    auto page_id = leaf->get_page_no();
    buffer_pool_manager_->unpin_page(leaf->get_page_id(), true);
    delete leaf;
    return page_id;
}

/**
 * @brief 用于删除B+树中含有指定key的键值对
 * @param key 要删除的key值
 * @param transaction 事务指针
 */
bool IxIndexHandle::delete_entry(const char *key, Transaction *transaction) {
    auto target = find_leaf_page(key, Operation::DELETE, transaction);
    IxNodeHandle *target_node_hdl = target.first;
    bool *root_is_latch = new bool(target.second);

    if (target_node_hdl->get_size() == target_node_hdl->remove(key)) {
        // 删除失败
        buffer_pool_manager_->unpin_page(target_node_hdl->get_page_id(), false);
        delete target_node_hdl;
        return false;
    } else {
        bool need_delete = coalesce_or_redistribute(target_node_hdl, transaction, root_is_latch);
        if (need_delete) {
            buffer_pool_manager_->delete_page(target_node_hdl->get_page_id());
        }
        delete target_node_hdl;
        delete root_is_latch;

        return true;
    }
}

/**
 * @brief 用于处理合并和重分配的逻辑，用于删除键值对后调用
 *
 * @param node 执行完删除操作的结点
 * @param transaction 事务指针
 * @param root_is_latched 传出参数：根节点是否上锁，用于并发操作
 * @return 是否需要删除结点
 * @note User needs to first find the sibling of input page.
 * If sibling's size + input page's size >= 2 * page's minsize, then redistribute.
 * Otherwise, merge(Coalesce).
 */
bool IxIndexHandle::coalesce_or_redistribute(IxNodeHandle *node, Transaction *transaction, bool *root_is_latched) {
    // 1. 判断node结点是否为根节点
    //    1.1 如果是根节点，需要调用AdjustRoot() 函数来进行处理，返回根节点是否需要被删除
    //    1.2 如果不是根节点，并且不需要执行合并或重分配操作，则直接返回false，否则执行2
    // 2. 获取node结点的父亲结点
    // 3. 寻找node结点的兄弟结点（优先选取前驱结点）
    // 4. 如果node结点和兄弟结点的键值对数量之和，能够支撑两个B+树结点（即node.size+neighbor.size >=
    // NodeMinSize*2)，则只需要重新分配键值对（调用Redistribute函数）
    // 5. 如果不满足上述条件，则需要合并两个结点，将右边的结点合并到左边的结点（调用Coalesce函数）

    // 1. 判断node结点是否为根节点
    if (node->is_root_page()) {
        //    1.1 如果是根节点，需要调用AdjustRoot() 函数来进行处理，返回根节点是否需要被删除
        bool need_delete = adjust_root(node);
        return need_delete;
    } else {
        if (node->get_size() >= node->get_min_size()) {
            return false;
        }
        // 2. 获取node结点的父亲结点
        auto parent_node_hdl = fetch_node(node->get_parent_page_no());
        int index = parent_node_hdl->find_child(node);
        // 3. 寻找node结点的兄弟结点（优先选取前驱结点）
        IxNodeHandle *neighbor_node_hdl = fetch_node(
            (index == 0) ? parent_node_hdl->value_at(1) : parent_node_hdl->value_at(index - 1));

        // 4. 如果node结点和兄弟结点的键值对数量之和，能够支撑两个B+树结点（即node.size+neighbor.size >=
        // NodeMinSize*2)，则只需要重新分配键值对（调用Redistribute函数）
        if (neighbor_node_hdl->get_size() + node->get_size() >= node->get_min_size() * 2) {
            redistribute(neighbor_node_hdl, node, parent_node_hdl, index);
            assert(neighbor_node_hdl->get_size() >= neighbor_node_hdl->get_min_size() &&
                node->get_size() >= node->get_min_size());

            buffer_pool_manager_->unpin_page(parent_node_hdl->get_page_id(), true);
            delete parent_node_hdl;
            buffer_pool_manager_->unpin_page(neighbor_node_hdl->get_page_id(), true);
            delete neighbor_node_hdl;

            return false;
        } else {
            bool parent_need_delete = coalesce(&neighbor_node_hdl, &node, &parent_node_hdl, index, transaction,
                                               root_is_latched);
            // 这里处理删除 parent 节点的page,合并等操作在coal的里面已经处理过了
            // 因为cod函数不会删除传入的节点，所以删除parent需要在这里执行
            buffer_pool_manager_->unpin_page(parent_node_hdl->get_page_id(), true);
            if (parent_need_delete) {
                buffer_pool_manager_->delete_page(parent_node_hdl->get_page_id());
            }
            delete parent_node_hdl;

            buffer_pool_manager_->unpin_page(neighbor_node_hdl->get_page_id(), true);
            delete neighbor_node_hdl;

            return true;
        }
    }
}

/**
 * @brief 用于当根结点被删除了一个键值对之后的处理
 * @param old_root_node 原根节点
 * @return bool 根结点是否需要被删除
 * @note size of root page can be less than min size and this method is only called within coalesce_or_redistribute()
 */
bool IxIndexHandle::adjust_root(IxNodeHandle *old_root_node) {
    // 1. 如果old_root_node是内部结点，并且大小为1，则直接把它的孩子更新成新的根结点
    // 2. 如果old_root_node是叶结点，且大小为0，则直接更新root page
    // 3. 除了上述两种情况，不需要进行操作

    // 1. 如果old_root_node是内部结点，并且大小为1，则直接把它的孩子更新成新的根结点
    if (!old_root_node->is_leaf_page() && old_root_node->get_size() == 1) {
        auto new_root_node_hdl = fetch_node(old_root_node->value_at(0));
        new_root_node_hdl->set_parent_page_no(INVALID_PAGE_ID);
        file_hdr_->root_page_ = new_root_node_hdl->get_page_no();

        release_node_handle(*old_root_node);
        // delete new_root_node_hdl;
        buffer_pool_manager_->unpin_page(new_root_node_hdl->get_page_id(), true);
        delete new_root_node_hdl;
        return true;
    }
    // 2. 如果old_root_node是叶结点，且大小为0，则直接更新root page
    if (old_root_node->is_leaf_page() && old_root_node->get_size() == 0) {
        release_node_handle(*old_root_node);
        file_hdr_->root_page_ = INVALID_PAGE_ID;
        return true;
    }
    // 3. 除了上述两种情况，不需要进行操作
    return false;
}

/**
 * @brief 重新分配node和兄弟结点neighbor_node的键值对
 * Redistribute key & value pairs from one page to its sibling page. If index == 0, move sibling page's first key
 * & value pair into end of input "node", otherwise move sibling page's last key & value pair into head of input "node".
 *
 * @param neighbor_node sibling page of input "node"
 * @param node input from method coalesceOrRedistribute()
 * @param parent the parent of "node" and "neighbor_node"
 * @param index node在parent中的rid_idx
 * @note node是之前刚被删除过一个key的结点
 * index=0，则neighbor是node后继结点，表示：node(left)      neighbor(right)
 * index>0，则neighbor是node前驱结点，表示：neighbor(left)  node(right)
 * 注意更新parent结点的相关kv对
 */
void IxIndexHandle::redistribute(IxNodeHandle *neighbor_node, IxNodeHandle *node, IxNodeHandle *parent, int index) {
    // 1. 通过index判断neighbor_node是否为node的前驱结点
    // 2. 从neighbor_node中移动一个键值对到node结点中
    // 3. 更新父节点中的相关信息，并且修改移动键值对对应孩字结点的父结点信息（maintain_child函数）
    // 注意：neighbor_node的位置不同，需要移动的键值对不同，需要分类讨论

    // 1. 通过index判断neighbor_node是否为node的前驱结点
    if (index != 0) {
        // nei 是前驱节点， 更新node的第一个key sib <- node
        // 2. 从neighbor_node中移动一个键值对到node结点中
        index = neighbor_node->get_size() - 1;
        node->insert_pair(0, neighbor_node->get_key(index), *neighbor_node->get_rid(index));
        neighbor_node->erase_pair(index);

        // 3. 更新父节点中的相关信息，并且修改移动键值对对应孩字结点的父结点信息（maintain_child函数）
        // pair移到node里了，所以只需node维护child的parent
        maintain_child(node, 0);
        // 插入到node的最前面，所以parent对应的key要改变
        maintain_parent(node);
    } else {
        // node是前驱节点 node <- sib
        node->insert_pair(node->get_size(), neighbor_node->get_key(0), *neighbor_node->get_rid(0));
        neighbor_node->erase_pair(0);
        maintain_parent(neighbor_node);
        maintain_child(node, node->get_size() - 1);
    }
}

/**
 * @brief 合并(Coalesce)函数是将node和其直接前驱进行合并，也就是和它左边的neighbor_node进行合并；
 * 假设node一定在右边。如果上层传入的index=0，说明node在左边，那么交换node和neighbor_node，保证node在右边；合并到左结点，实际上就是删除了右结点；
 * Move all the key & value pairs from one page to its sibling page, and notify buffer pool manager to delete this page.
 * Parent page must be adjusted to take info of deletion into account. Remember to deal with coalesce or redistribute
 * recursively if necessary.
 *
 * @param neighbor_node sibling page of input "node" (neighbor_node是node的前结点)
 * @param node input from method coalesceOrRedistribute() (node结点是需要被删除的)
 * @param parent parent page of input "node"
 * @param index node在parent中的rid_idx
 * @return true means parent node should be deleted, false means no deletion happend
 * @note Assume that *neighbor_node is the left sibling of *node (neighbor -> node)
 */
bool IxIndexHandle::coalesce(IxNodeHandle **neighbor_node, IxNodeHandle **node, IxNodeHandle **parent, int index,
                             Transaction *transaction, bool *root_is_latched) {
    // 1. 用index判断neighbor_node是否为node的前驱结点，若不是则交换两个结点，让neighbor_node作为左结点，node作为右结点
    if (index == 0) {
        IxNodeHandle **tmp = node;
        node = neighbor_node;
        neighbor_node = tmp;
        index++;
    }

    // 2. 把node结点的键值对移动到neighbor_node中，并更新node结点孩子结点的父节点信息（调用maintain_child函数）
    int before_size = (*neighbor_node)->get_size();
    (*neighbor_node)->insert_pairs(before_size, (*node)->get_key(0), (*node)->get_rid(0), (*node)->get_size());
    int after_size = (*neighbor_node)->get_size();
    for (int i = before_size; i < after_size; ++i) {
        maintain_child(*neighbor_node, i);
    }

    // 提示：如果是叶子结点且为最右叶子结点，需要更新file_hdr_.last_leaf
    if ((*node)->get_page_no() == file_hdr_->last_leaf_) {
        file_hdr_->last_leaf_ = (*neighbor_node)->get_page_no();
    }

    // 3. 释放和删除node结点，并删除parent中node结点的信息，返回parent是否需要被删除
    if ((*node)->is_leaf_page()) {
        erase_leaf(*node);
    }
    release_node_handle(**node);
    (*parent)->erase_pair(index);
    // cod函数会决定是不是删除，这里只需要返回parent就行
    // buffer_pool_manager_->delete_page((*node)->get_page_id());

    // parent 被删除了一个 entry 所以要检查大小
    return coalesce_or_redistribute(*parent, transaction, root_is_latched);
}

/**
 * @brief 这里把iid转换成了rid，即iid的slot_no作为node的rid_idx(key_idx)
 * node其实就是把slot_no作为键值对数组的下标
 * 换而言之，每个iid对应的索引槽存了一对(key,rid)，指向了(要建立索引的属性首地址,插入/删除记录的位置)
 *
 * @param iid
 * @return Rid
 * @note iid和rid存的不是一个东西，rid是上层传过来的记录位置，iid是索引内部生成的索引槽位置
 */
Rid IxIndexHandle::get_rid(const Iid &iid) const {
    IxNodeHandle *node = fetch_node(iid.page_no);
    if (iid.slot_no >= node->get_size()) {
        throw IndexEntryNotFoundError();
    }
    auto rid = *(node->get_rid(iid.slot_no));
    buffer_pool_manager_->unpin_page(node->get_page_id(), false); // unpin it!
    delete node;
    return rid;
}

/**
 * @brief FindLeafPage + lower_bound
 *
 * @param key
 * @return Iid
 * @note 上层传入的key本来是int类型，通过(const char *)&key进行了转换
 * 可用*(int *)key转换回去
 */
Iid IxIndexHandle::lower_bound(const char *key) {
    std::pair<IxNodeHandle *, bool> entry = find_leaf_page(key, Operation::FIND, nullptr);
    if (!entry.first) {
        return Iid{-1, -1};
    }
    IxNodeHandle *node = entry.first;
    int key_idx = node->lower_bound(key);

    Iid iid;
    if (key_idx == node->get_size() && node->get_page_no() != file_hdr_->last_leaf_) {
        iid = {.page_no = node->get_next_leaf(), .slot_no = 0};
    } else {
        iid = {.page_no = node->get_page_no(), .slot_no = key_idx};
    }
    buffer_pool_manager_->unpin_page(node->get_page_id(), false);

    delete node;
    return iid;
}

/**
 * @brief FindLeafPage + upper_bound
 *
 * @param key
 * @return Iid
 */
Iid IxIndexHandle::upper_bound(const char *key) {
    std::pair<IxNodeHandle *, bool> entry = find_leaf_page(key, Operation::FIND, nullptr);
    if (!entry.first) {
        return Iid{-1, -1};
    }
    IxNodeHandle *node = entry.first;
    int key_idx = node->upper_bound(key);
    Iid iid;
    if (key_idx == node->get_size() && node->get_page_no() != file_hdr_->last_leaf_) {
        iid = {.page_no = node->get_next_leaf(), .slot_no = 0};
    } else {
        iid = {.page_no = node->get_page_no(), .slot_no = key_idx};
    }

    buffer_pool_manager_->unpin_page(node->get_page_id(), false);

    delete node;
    return iid;
}

/**
 * @brief 指向最后一个叶子的最后一个结点的后一个
 * 用处在于可以作为IxScan的最后一个
 *
 * @return Iid
 */
Iid IxIndexHandle::leaf_end() const {
    IxNodeHandle *node = fetch_node(file_hdr_->last_leaf_);
    Iid iid = {.page_no = file_hdr_->last_leaf_, .slot_no = node->get_size()};

    buffer_pool_manager_->unpin_page(node->get_page_id(), false);
    delete node;

    return iid;
}

/**
 * @brief 指向第一个叶子的第一个结点
 * 用处在于可以作为IxScan的第一个
 *
 * @return Iid
 */
Iid IxIndexHandle::leaf_begin() const {
    Iid iid = {.page_no = file_hdr_->first_leaf_, .slot_no = 0};

    return iid;
}

/**
 * @brief 获取一个指定结点
 *
 * @param page_no
 * @return IxNodeHandle*
 * @note pin the page, remember to unpin it outside!
 */
IxNodeHandle *IxIndexHandle::fetch_node(int page_no) const {
    Page *page = buffer_pool_manager_->fetch_page(PageId{fd_, page_no});
    IxNodeHandle *node = new IxNodeHandle(file_hdr_, page);

    return node;
}

/**
 * @brief 创建一个新结点
 *
 * @return IxNodeHandle*
 * @note pin the page, remember to unpin it outside!
 * 注意：对于Index的处理是，删除某个页面后，认为该被删除的页面是free_page
 * 而first_free_page实际上就是最新被删除的页面，初始为IX_NO_PAGE
 * 在最开始插入时，一直是create node，那么first_page_no一直没变，一直是IX_NO_PAGE
 * 与Record的处理不同，Record将未插入满的记录页认为是free_page
 */
IxNodeHandle *IxIndexHandle::create_node() {
    IxNodeHandle *node;
    file_hdr_->num_pages_++;

    PageId new_page_id = {.fd = fd_, .page_no = INVALID_PAGE_ID};

    Page *page = buffer_pool_manager_->new_page(&new_page_id);
    node = new IxNodeHandle(file_hdr_, page);

    return node;
}

/**
 * @brief 从node开始更新其父节点的第一个key，一直向上更新直到根节点
 *
 * @param node
 */
void IxIndexHandle::maintain_parent(IxNodeHandle *node) {
    IxNodeHandle *curr = node;
    while (curr->get_parent_page_no() != IX_NO_PAGE) {
        IxNodeHandle *parent = fetch_node(curr->get_parent_page_no());
        int rank = parent->find_child(curr);
        char *parent_key = parent->get_key(rank);
        char *child_first_key = curr->get_key(0);
        if (memcmp(parent_key, child_first_key, file_hdr_->col_tot_len_) == 0) {
            delete parent;

            if (curr != node) {
                buffer_pool_manager_->unpin_page(curr->get_page_id(), true);
                delete curr;
            }
            break;
        }
        memcpy(parent_key, child_first_key, file_hdr_->col_tot_len_);

        if (curr != node) {
            buffer_pool_manager_->unpin_page(curr->get_page_id(), true);
            delete curr;
        }

        curr = parent;
        buffer_pool_manager_->unpin_page(parent->get_page_id(), true);
    }
}


/**
 * @brief 要删除leaf之前调用此函数，更新leaf前驱结点的next指针和后继结点的prev指针
 *
 * @param leaf 要删除的leaf
 */
void IxIndexHandle::erase_leaf(IxNodeHandle *leaf) {
    IxNodeHandle *prev = fetch_node(leaf->get_prev_leaf());
    prev->set_next_leaf(leaf->get_next_leaf());

    buffer_pool_manager_->unpin_page(prev->get_page_id(), true);
    delete prev;

    IxNodeHandle *next = fetch_node(leaf->get_next_leaf());
    next->set_prev_leaf(leaf->get_prev_leaf());

    buffer_pool_manager_->unpin_page(next->get_page_id(), true);
    delete next;
}

/**
 * @brief 删除node时，更新file_hdr_.num_pages
 *
 * @param node
 */
void IxIndexHandle::release_node_handle(IxNodeHandle &node) { file_hdr_->num_pages_--; }

/**
 * @brief 将node的第child_idx个孩子结点的父节点置为node
 */
void IxIndexHandle::maintain_child(IxNodeHandle *node, int child_idx) {
    if (!node->is_leaf_page()) {
        int child_page_no = node->value_at(child_idx);
        IxNodeHandle *child = fetch_node(child_page_no);
        child->set_parent_page_no(node->get_page_no());

        buffer_pool_manager_->unpin_page(child->get_page_id(), true);
        delete child;
    }
}
