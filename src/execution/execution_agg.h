/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */


#include <utility>
#include "executor_abstract.h"

struct Hasher {
  std::size_t operator()(const std::vector<Value>& vec) const {
    std::size_t hash = vec.size();
    for(const auto& val : vec) {
      hash ^= val.hash();
    }
    return hash;
  }
};


class AggExecutor : public AbstractExecutor {
 private:
  std::unique_ptr<AbstractExecutor> prev;
  std::vector<AggColumnMeta> agg_metas;
  std::vector<AggColumnMeta> group_cols;
  std::vector<HavingCondition> having_conds;
  std::unordered_map<std::vector<Value>,std::vector<AggrValue>,Hasher> having_results;
  std::vector<ColMeta> col_metas;
  std::map<std::string,char *> map;
  size_t length;
  std::unordered_map<std::vector<Value>, std::vector<AggrValue>,Hasher> group_res;
  std::vector<std::vector<Value>> res_keys;
  size_t res_idx;
  Context *ctx;
  bool count0 = false;
  SmManager* sm_manager_;

 public:
  AggExecutor(std::unique_ptr<AbstractExecutor> prev,
              std::vector<AggColumn> a_cols,
              std::vector<TabCol> g_cols,
              std::vector<HavingCondition> h_conds,
              SmManager* sm_manager_,
              Context *context)
      : prev(std::move(prev)), having_conds(std::move(h_conds)), ctx(context),sm_manager_(sm_manager_) {
      // : prev(std::move(prev)), ctx(context),sm_manager_(sm_manager_) {
      TabMeta tab;
      map.clear();
      // 处理别名
      if(!a_cols.empty()) {
        tab = sm_manager_->db_.get_table(a_cols[0].col.tab_name);
      }else {
        tab = sm_manager_->db_.get_table(g_cols[0].tab_name);
      }
      int offset = 0;
      for(auto &g_col : g_cols){
        AggColumnMeta agg_meta;
        ColMeta col_meta;
        col_meta = *tab.get_col(g_col.col_name);
        agg_meta.col = col_meta;
        col_meta.offset = offset;
        col_meta.tab_name = g_col.tab_name;
        col_meta.name = g_col.col_name;
        col_meta.ailas = g_col.alias;
        col_metas.push_back(col_meta);
        group_cols.push_back(agg_meta);
        offset+=col_meta.len;
      }
      // 处理聚合函数
      for(auto &a_col : a_cols){
        AggColumnMeta agg_meta;
        ColMeta col_meta;
        agg_meta.agg_type = a_col.agg_type;
        col_meta.offset = offset;
        if(a_col.col.col_name != "*"){
          agg_meta.col = *tab.get_col(a_col.col.col_name);
          if(agg_meta.col.type == TYPE_STRING && agg_meta.agg_type == ast::AggType::SUM ){
                throw InternalError("String type can only be used in COUNT function");
          }
          col_meta.tab_name = a_col.col.tab_name;
          col_meta.name = a_col.col.col_name;
          col_meta.ailas = a_col.col.alias;
        }else {
          agg_meta.agg_type = ast::AggType::COUNT_ALL;
          agg_meta.col.name = "*";
          agg_meta.col.tab_name = "*";
          agg_meta.col.type = TYPE_INT;
          agg_meta.col.len = sizeof(int);
          col_meta.tab_name = "*";
          col_meta.name = "*";
          col_meta.ailas = a_col.col.alias;
        }
        GetCol(agg_meta, col_meta);
        col_metas.push_back(col_meta);
        offset+=col_meta.len;
        agg_metas.push_back(agg_meta);
      }
      
      for(auto &cond : having_conds) {
        AggColumnMeta agg_meta;

        if(cond.is_agg) {
          agg_meta.agg_type = cond.agg_type;
          if(cond.lhs_col.col_name != "*") {
            agg_meta.col = *tab.get_col(cond.lhs_col.col_name);
            // string且非Count类型
            if(agg_meta.col.type == TYPE_STRING && agg_meta.agg_type != ast::AggType::COUNT && agg_meta.agg_type != ast::AggType::COUNT_ALL){
              throw InternalError("String type can only be used in COUNT function");
            }
          }else {
            agg_meta.agg_type = ast::AggType::COUNT_ALL;
          }
        }
        cond.agg_col = agg_meta;
      }
      length = GetLen(agg_metas,group_cols);
      res_idx = 0;
    }

    bool is_end() const override {
      return res_idx >= res_keys.size();
    }


    const std::vector<ColMeta> &cols() const override {
      return this->col_metas;
    }

    void beginTuple() override {
      group_res.clear();
      map.clear();
      res_keys.clear();
      having_results.clear();
      count0 = false;
      prev->beginTuple();

      if(group_cols.empty()){
        std::vector<Value> key;
        group_res[key] = std::vector<AggrValue>(agg_metas.size());
        res_keys.push_back(key);
      }

      if(prev->is_end()){
        
        bool all_cnt = true;
        for(auto agg : agg_metas){
          if(agg.agg_type != ast::AggType::COUNT && agg.agg_type != ast::AggType::COUNT_ALL){
            all_cnt = false;
            break;
          }
        }
        if(all_cnt){
          count0 = true;
        }
        if (!group_res.empty() || !having_results.empty()) {
          Finalize();
        }
        res_idx = 0;
        return;
      }
      while (!prev->is_end()) {
        auto tuple = prev->Next();
        if(tuple == nullptr) {
            prev->nextTuple();
            continue;
        }
        Process(tuple);
        map.clear();
        prev->nextTuple();
      }

      if (!group_res.empty() || !having_results.empty()) {
        Finalize();
      }
      res_idx = 0;

       while (res_idx < res_keys.size() && !having_conds.empty() && !CheckHaving(res_keys[res_idx])){
          res_idx++;
       }
    }

    void nextTuple() override {
      if (res_idx < res_keys.size()) {
          res_idx++;
          while (res_idx < res_keys.size() && !having_conds.empty() && !CheckHaving(res_keys[res_idx])) {
              res_idx++;
          }
      }
    }

    std::unique_ptr<RmRecord> Next() override {
      if (is_end()) {
        return nullptr;
      }
      if(count0){
        auto res = std::make_unique<RmRecord>(sizeof(int));
        *(int *)res->data = 0;
        return res;
      }
      auto &key = res_keys[res_idx];
      auto &result = group_res[key];
      auto res = std::make_unique<RmRecord>(length);
      Merge(key, result, res);
      return res;
    }

    size_t tupleLen() const override {
      return length;
    }

    Rid &rid() override {
      return prev->rid();
    }

   private:


    void GetCol(AggColumnMeta &aCol,ColMeta &col) const {
        if (aCol.agg_type == ast::AggType::SUM)
        {
          col.type = aCol.col.type;
          col.len = aCol.col.len;
        }
        else if (aCol.agg_type == ast::AggType::COUNT || aCol.agg_type == ast::AggType::COUNT_ALL)
        {
          col.type = TYPE_INT;
          col.len = sizeof(int);
        }
        else if (aCol.agg_type == ast::AggType::AVG)
        {
          col.type = TYPE_FLOAT;
          col.len = sizeof(float);
        }
        else if (aCol.agg_type == ast::AggType::MIN || aCol.agg_type == ast::AggType::MAX)
        {
          col.type = aCol.col.type;
          col.len = aCol.col.len;
        }
    }


    size_t GetLen(std::vector<AggColumnMeta> &aggMetas, std::vector<AggColumnMeta> &groupByCols) {
      size_t len = 0;
      for (auto &col : groupByCols) {
        len += col.col.len;
      }
      for (auto &a_col : aggMetas) {
        ast::AggType type = a_col.agg_type;
        if (type == ast::AggType::SUM)
        {
            len += a_col.col.len;
        }
        else if (type == ast::AggType::COUNT || type == ast::AggType::COUNT_ALL)
        {
            len += sizeof(int);
        }
        else if (type == ast::AggType::AVG)
        {
            len += sizeof(float);
        }
        else if (type == ast::AggType::MIN || type == ast::AggType::MAX)
        {
            len += a_col.col.len;
        }  
      }
      return len;
    }

    void Process(std::unique_ptr<RmRecord> &tuple) {
      std::vector<Value> key;
      for(auto g_col : group_cols){
        map[g_col.col.name] = tuple->data + g_col.col.offset;
        key.emplace_back(g_col.col.type,tuple->data + g_col.col.offset,g_col.col.len);
      }
      for(auto a_col : agg_metas){
        map[a_col.col.name] = tuple->data + a_col.col.offset;
      }
      for(auto & cond : having_conds) {
        map[cond.agg_col.col.name] = tuple->data + cond.agg_col.col.offset;
      }
      if (group_res.find(key) == group_res.end()) {
        std::vector<AggrValue> agg_vals(agg_metas.size());
        // 正确初始化每个聚合值的类型
        for (size_t i = 0; i < agg_metas.size(); i++) {
          agg_vals[i].type = agg_metas[i].col.type;
          agg_vals[i].int_val = 0;
          agg_vals[i].float_val = 0.0f;
          agg_vals[i].count_val = 0;
          agg_vals[i].min_flag = false;
          agg_vals[i].max_flag = false;
        }
        group_res[key] = std::move(agg_vals);
        res_keys.push_back(key);
      }
      if(!having_conds.empty()) {
        if(having_results.find(key) == having_results.end()) {
          std::vector<AggrValue> having_vals(having_conds.size());
          // 正确初始化每个having聚合值的类型
          for (size_t i = 0; i < having_conds.size(); i++) {
            having_vals[i].type = having_conds[i].agg_col.col.type;
            having_vals[i].int_val = 0;
            having_vals[i].float_val = 0.0f;
            having_vals[i].count_val = 0;
            having_vals[i].min_flag = false;
            having_vals[i].max_flag = false;
          }
          having_results[key] = std::move(having_vals);
        }
      }

      std::vector<AggrValue>& agg_res = group_res[key];
      for (size_t i = 0 ;i<agg_metas.size();i++) {
        Calculate(agg_metas[i],agg_res[i]);
      }
      std::vector<AggrValue>& having_res = having_results[key];
      for(size_t i=0;i<having_conds.size();i++) {
        auto &cond = having_conds[i];
        Calculate(cond.agg_col,having_res[i]);
      }
    }

    void Calculate(const AggColumnMeta &agg_meta,AggrValue& res) {
      char *data = map[agg_meta.col.name];
      if (agg_meta.agg_type == ast::AggType::COUNT || agg_meta.agg_type == ast::AggType::COUNT_ALL) {
        res.type = TYPE_INT;
        res.count_val++;
      } else if (agg_meta.agg_type == ast::AggType::SUM) {
        res.type = agg_meta.col.type;
        if (agg_meta.col.type == TYPE_INT) {
          // 确保初始化为0，避免累加到垃圾值
          if (res.count_val == 0) {
            res.int_val = *(int *)data;
            res.count_val = 1;
          } else {
            res.int_val += *(int *)data;
            res.count_val++;
          }
        } else if (agg_meta.col.type == TYPE_FLOAT) {
          // 确保初始化为0.0，避免累加到垃圾值
          if (res.count_val == 0) {
            res.float_val = *(float *)data;
            res.count_val = 1;
          } else {
            res.float_val += *(float *)data;
            res.count_val++;
          }
        }
      }else if(agg_meta.agg_type == ast::AggType::MAX){
        res.type = agg_meta.col.type;
        if(!res.max_flag){
          if(agg_meta.col.type == TYPE_INT) res.int_val = *(int *)data;
          else if(agg_meta.col.type == TYPE_FLOAT) res.float_val = *(float *)data;
          else if(agg_meta.col.type == TYPE_STRING) res.str_val = std::string(data, agg_meta.col.len);
          res.max_flag = true;
        } else {
          if(agg_meta.col.type == TYPE_INT) res.int_val = std::max(res.int_val, *(int *)data);
          else if(agg_meta.col.type == TYPE_FLOAT) res.float_val = std::max(res.float_val, *(float *)data);
          else if(agg_meta.col.type == TYPE_STRING) {
              res.str_val = std::max(res.str_val, std::string(data, agg_meta.col.len));
          }
        }
    }else if(agg_meta.agg_type == ast::AggType::MIN){
        res.type = agg_meta.col.type;
        if(!res.min_flag){
          if(agg_meta.col.type == TYPE_INT) res.int_val = *(int *)data;
          else if(agg_meta.col.type == TYPE_FLOAT) res.float_val = *(float *)data;
          else if(agg_meta.col.type == TYPE_STRING) res.str_val = std::string(data, agg_meta.col.len);
          res.min_flag = true;
        } else {
          if(agg_meta.col.type == TYPE_INT) res.int_val = std::min(res.int_val, *(int *)data);
          else if(agg_meta.col.type == TYPE_FLOAT) res.float_val = std::min(res.float_val, *(float *)data);
          else if(agg_meta.col.type == TYPE_STRING) {
              res.str_val = std::min(res.str_val, std::string(data, agg_meta.col.len));
          }
        }
    } 
    else if (agg_meta.agg_type == ast::AggType::AVG) {
      res.type = TYPE_FLOAT;
      if (res.count_val == 0) {
          if (agg_meta.col.type == TYPE_INT) {
              res.float_val = static_cast<float>(*(int *)data);
          } else if (agg_meta.col.type == TYPE_FLOAT) {
              res.float_val = *(float *)data;
          } else {
              throw InternalError("AVG function can only be used with INT or FLOAT types.");
          }
          res.count_val = 1;
      } 
      else {
          if (agg_meta.col.type == TYPE_INT) {
              res.float_val += static_cast<float>(*(int *)data);
          } else if (agg_meta.col.type == TYPE_FLOAT) {
              res.float_val += *(float *)data;
          }
          res.count_val++;
      }
    }
    else{
      throw std::runtime_error("Unknown Agg Error");
    }
 }


    void Merge(std::vector<Value> &key, std::vector<AggrValue> &result, std::unique_ptr<RmRecord> &res) {

      size_t offset = 0;
      for (auto &val : key) {
        size_t len = val.get_len();
        memcpy(res->data + offset, val.get_data(),len);
        offset += len;
      }
      for (auto &agg_val : result) {
        size_t len_to_copy = 0;
        char* data_to_copy = nullptr;
        len_to_copy = agg_val.get_len();
        data_to_copy = agg_val.get_data();
        if (data_to_copy == nullptr) {
          throw std::runtime_error("Attempted to merge an AggValue with null data.");
        }

        memcpy(res->data + offset, agg_val.get_data(), len_to_copy);
        offset += len_to_copy;
      }
    }


    bool CheckHaving(const std::vector<Value>& key) {
        for(int i=0;i<having_conds.size();i++) {
          auto hRes = having_results[key];
          
          ColType left_t = hRes[i].type;
          char *left = hRes[i].get_data();

          ColType right_t = having_conds[i].rhs_val.type;
          char *right = having_conds[i].rhs_val.get_data();

          int cmp = 0;

          if(left_t == TYPE_INT && right_t == TYPE_FLOAT) {
            char* left_float = new char[4];
            *(float*)left_float = *(int*)left;
            cmp = ix_compare(left_float, right, right_t, hRes[i].get_len());
            delete[] left_float;
          }
          else if(left_t == TYPE_FLOAT && right_t == TYPE_INT) {
            char* right_float = new char[4];
            *(float*)right_float = *(int*)right;
            cmp = ix_compare(left, right_float, left_t, hRes[i].get_len());
            delete[] right_float;
          }
          else {
            cmp = ix_compare(left, right, right_t, hRes[i].get_len());
          }
          if (having_conds[i].op == OP_EQ) {
            if(cmp != 0) return false;
          } else if (having_conds[i].op == OP_NE) {
            if(cmp == 0) return false;
          } else if (having_conds[i].op == OP_LT) {
            if(cmp >= 0) return false;
          } else if (having_conds[i].op == OP_GT) {
            if(cmp <= 0) return false;
          } else if (having_conds[i].op == OP_LE) {
            if(cmp > 0) return false;
          } else if (having_conds[i].op == OP_GE) {
            if(cmp < 0) return false;
          } else {
            throw std::runtime_error("Unexpected op type");
          }
        }
      return true;
      }
      
    void Finalize() {
      // for (auto const& [key, agg_vals] : group_res) {
      for (auto & [key, agg_vals] : group_res) {
        for (size_t i = 0; i < agg_metas.size(); ++i) {
          const AggColumnMeta& current_agg_meta = agg_metas[i];
          // AggrValue& current_agg_res = group_res[key][i];
          AggrValue& current_agg_res = agg_vals[i];

          if (current_agg_meta.agg_type == ast::AggType::AVG) {
            if (current_agg_res.count_val > 0) {
                current_agg_res.set_float(current_agg_res.float_val / current_agg_res.count_val);
            } else {
                current_agg_res.set_float(0.0f);
            }
          }
          else if (current_agg_meta.agg_type == ast::AggType::SUM) {
            // SUM类型不需要额外处理，值已经在Calculate中正确累加
            // 但需要确保类型正确设置
            if (current_agg_meta.col.type == TYPE_INT) {
              current_agg_res.set_int(current_agg_res.int_val);
            } else if (current_agg_meta.col.type == TYPE_FLOAT) {
              current_agg_res.set_float(current_agg_res.float_val);
            }
          }
          else if (current_agg_meta.agg_type == ast::AggType::MAX) {
            // MAX类型确保类型正确设置
            if (current_agg_meta.col.type == TYPE_INT) {
              current_agg_res.set_int(current_agg_res.int_val);
            } else if (current_agg_meta.col.type == TYPE_FLOAT) {
              current_agg_res.set_float(current_agg_res.float_val);
            } else if (current_agg_meta.col.type == TYPE_STRING) {
              current_agg_res.set_str(current_agg_res.str_val);
            }
          }
          else if (current_agg_meta.agg_type == ast::AggType::MIN) {
            // MIN类型确保类型正确设置
            if (current_agg_meta.col.type == TYPE_INT) {
              current_agg_res.set_int(current_agg_res.int_val);
            } else if (current_agg_meta.col.type == TYPE_FLOAT) {
              current_agg_res.set_float(current_agg_res.float_val);
            } else if (current_agg_meta.col.type == TYPE_STRING) {
              current_agg_res.set_str(current_agg_res.str_val);
            }
          }
          else if (current_agg_meta.agg_type == ast::AggType::COUNT ||
              current_agg_meta.agg_type == ast::AggType::COUNT_ALL) {
            current_agg_res.int_val = current_agg_res.count_val;
          }
        }
      }

      for (auto const& [key, having_agg_vals] : having_results) {
        for (size_t i = 0; i < having_conds.size(); ++i) {
            AggrValue& current_having_res = having_results[key][i];
          if (having_conds[i].is_agg && having_conds[i].agg_col.agg_type == ast::AggType::AVG) {
            if (current_having_res.count_val > 0) {
              current_having_res.set_float(current_having_res.float_val / current_having_res.count_val);
            } else {
              current_having_res.set_float(0.0f);
            }
          }
          else if (having_conds[i].agg_col.agg_type == ast::AggType::SUM) {
            // SUM类型确保类型正确设置
            if (having_conds[i].agg_col.col.type == TYPE_INT) {
              current_having_res.set_int(current_having_res.int_val);
            } else if (having_conds[i].agg_col.col.type == TYPE_FLOAT) {
              current_having_res.set_float(current_having_res.float_val);
            }
          }
          else if (having_conds[i].agg_col.agg_type == ast::AggType::MAX) {
            // MAX类型确保类型正确设置
            if (having_conds[i].agg_col.col.type == TYPE_INT) {
              current_having_res.set_int(current_having_res.int_val);
            } else if (having_conds[i].agg_col.col.type == TYPE_FLOAT) {
              current_having_res.set_float(current_having_res.float_val);
            } else if (having_conds[i].agg_col.col.type == TYPE_STRING) {
              current_having_res.set_str(current_having_res.str_val);
            }
          }
          else if (having_conds[i].agg_col.agg_type == ast::AggType::MIN) {
            // MIN类型确保类型正确设置
            if (having_conds[i].agg_col.col.type == TYPE_INT) {
              current_having_res.set_int(current_having_res.int_val);
            } else if (having_conds[i].agg_col.col.type == TYPE_FLOAT) {
              current_having_res.set_float(current_having_res.float_val);
            } else if (having_conds[i].agg_col.col.type == TYPE_STRING) {
              current_having_res.set_str(current_having_res.str_val);
            }
          }
          else if (having_conds[i].agg_col.agg_type == ast::AggType::COUNT ||
                  having_conds[i].agg_col.agg_type == ast::AggType::COUNT_ALL) {
              current_having_res.int_val = current_having_res.count_val;
          }
        }
      }
    }
  };
