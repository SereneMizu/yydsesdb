/* Copyright (c) 2023 Renmin University of China
RMDB is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
        http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include <cassert>
#include <cstring>
#include <ctime>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "defs.h"
#include "parser/ast.h"
#include "record/rm_defs.h"
#include "system/sm_meta.h"

constexpr std::size_t FNV_OFFSET_BASIS = 14695981039346656037ULL;
constexpr std::size_t FNV_PRIME = 1099511628211ULL;

class Query;
class AbstractExecutor;
class Plan;
class Analyze;

struct TabCol {
    std::string tab_name;
    std::string col_name;
    std::string alias;

    friend bool operator<(const TabCol& x, const TabCol& y) {
        return std::make_pair(x.tab_name, x.col_name) < std::make_pair(y.tab_name, y.col_name);
    }
};

struct Value {
    ColType type;  // type of value
    union {
        int int_val;      // int value
        float float_val;  // float value
    };
    std::string str_val;  // string value

    std::shared_ptr<RmRecord> raw;  // raw record buffer

    Value(const ColType& t, const char* val, int len) {
        type = t;
        switch (t) {
            case TYPE_INT:
                assert(len == sizeof(int));
                int_val = *(int*)(val);
                break;
            case TYPE_FLOAT:
                assert(len == sizeof(float));
                float_val = *(float*)(val);
                break;
            case TYPE_STRING:
                str_val = std::string(val, len);
                break;
            default:
                break;
        }
    }

    Value() {
        type = TYPE_NONE;
        int_val = 0;
        float_val = 0;
        str_val = "";
    }

    void set_int(int int_val_) {
        type = TYPE_INT;
        int_val = int_val_;
    }

    void set_float(float float_val_) {
        type = TYPE_FLOAT;
        float_val = float_val_;
    }

    void set_str(std::string str_val_) {
        type = TYPE_STRING;
        str_val = std::move(str_val_);
    }

    void init_raw(int len) {
        assert(raw == nullptr);
        raw = std::make_shared<RmRecord>(len);
        if (type == TYPE_INT) {
            assert(len == sizeof(int));
            *(int*)(raw->data) = int_val;
        } else if (type == TYPE_FLOAT) {
            assert(len == sizeof(float));
            *(float*)(raw->data) = float_val;
        } else if (type == TYPE_STRING) {
            if (len < (int)str_val.size()) {
                throw StringOverflowError();
            }
            memset(raw->data, 0, len);
            memcpy(raw->data, str_val.c_str(), str_val.size());
        }
    }

    float get_float() {
        if (type == TYPE_INT) {
            return (float)int_val;
        }
        return float_val;
    }

    int get_int() {
        if (type == TYPE_FLOAT) {
            return (int)float_val;
        }
        return int_val;
    }

    size_t get_len() const {
        switch (type) {
            case TYPE_INT:
                return sizeof(int);
            case TYPE_FLOAT:
                return sizeof(float);
            case TYPE_STRING:
                return str_val.size();
            default:
                throw std::runtime_error("Unknown type Error");
        }
        return 0;
    }

    char* get_data() {
        switch (type) {
            case TYPE_INT:
                return (char*)&int_val;
            case TYPE_FLOAT:
                return (char*)&float_val;
            case TYPE_STRING:
                return (char*)str_val.c_str();
            default:
                throw std::runtime_error("Unknown type Error");
        }
        return nullptr;
    }

    std::size_t hash() const {
        std::size_t hash = FNV_OFFSET_BASIS;
        switch (type) {
            case TYPE_INT: {
                const char* data_ptr = reinterpret_cast<const char*>(&int_val);
                for (std::size_t i = 0; i < sizeof(int); ++i) {
                    hash ^= static_cast<std::size_t>(data_ptr[i]);
                    hash *= FNV_PRIME;
                }
                break;
            }
            case TYPE_FLOAT: {
                const char* data_ptr = reinterpret_cast<const char*>(&float_val);
                for (std::size_t i = 0; i < sizeof(float); ++i) {
                    hash ^= static_cast<std::size_t>(data_ptr[i]);
                    hash *= FNV_PRIME;
                }
                break;
            }
            case TYPE_STRING: {
                for (char ch : str_val) {
                    hash ^= static_cast<std::size_t>(ch);
                    hash *= FNV_PRIME;
                }
                break;
            }
            case TYPE_NONE:
                throw InternalError("Cannot hash value with TYPE_NONE. Unknown type for hashing.");
            default:
                throw InternalError("Unknown value type encountered during hashing.");
        }
        return hash;
    }
    bool operator>(const Value &rhs) const {
        if (!checkType(type, rhs.type)) {
            throw RMDBError("类型不一致");
        }

        switch (type) {
            case TYPE_INT:
                if (rhs.type == TYPE_INT) {
                    return int_val > rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return int_val > rhs.float_val;
                }
            case TYPE_FLOAT:
                if (rhs.type == TYPE_INT) {
                    return float_val > rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return float_val > rhs.float_val;
                }
            case TYPE_STRING:
                return strcmp(str_val.c_str(), rhs.str_val.c_str()) > 0;
        }
        throw RMDBError("类型不一致");
    }

    bool operator<(const Value &rhs) const {
        if (!checkType(type, rhs.type)) {
            throw RMDBError("类型不一致");
        }

        switch (type) {
            case TYPE_INT:
                if (rhs.type == TYPE_INT) {
                    return int_val < rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return int_val < rhs.float_val;
                }
            case TYPE_FLOAT:
                if (rhs.type == TYPE_INT) {
                    return float_val < rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return float_val < rhs.float_val;
                }
            case TYPE_STRING:
                return strcmp(str_val.c_str(), rhs.str_val.c_str()) < 0;
        }

        throw RMDBError("类型不一致");
    }

    bool operator==(const Value &rhs) const {
        if (!checkType(type, rhs.type)) {
            return false;
        }

        switch (type) {
            case TYPE_INT:
                if (rhs.type == TYPE_INT) {
                    return int_val == rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return int_val == rhs.float_val;
                }
            case TYPE_FLOAT:
                if (rhs.type == TYPE_INT) {
                    return float_val == rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return float_val == rhs.float_val;
                }
            case TYPE_STRING:
                return strcmp(str_val.c_str(), rhs.str_val.c_str()) == 0;
        }

        throw RMDBError("类型不一致");
    }

    bool operator!=(const Value &rhs) const {
        return !(*this == rhs);
    }

    bool operator>=(const Value &rhs) const {
        if (!checkType(type, rhs.type)) {
            throw RMDBError("类型不一致");
        }

        switch (type) {
            case TYPE_INT:
                if (rhs.type == TYPE_INT) {
                    return int_val >= rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return int_val >= rhs.float_val;
                }
            case TYPE_FLOAT:
                if (rhs.type == TYPE_INT) {
                    return float_val >= rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return float_val >= rhs.float_val;
                }
            case TYPE_STRING:
                return strcmp(str_val.c_str(), rhs.str_val.c_str()) >= 0;
        }

        throw RMDBError("类型不一致");
    }

    bool operator<=(const Value &rhs) const {
        if (!checkType(type, rhs.type)) {
            throw RMDBError("类型不一致");
        }

        switch (type) {
            case TYPE_INT:
                if (rhs.type == TYPE_INT) {
                    return int_val <= rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return int_val <= rhs.float_val;
                }
            case TYPE_FLOAT:
                if (rhs.type == TYPE_INT) {
                    return float_val <= rhs.int_val;
                } else if (rhs.type == TYPE_FLOAT) {
                    return float_val <= rhs.float_val;
                }
            case TYPE_STRING:
                return strcmp(str_val.c_str(), rhs.str_val.c_str()) <= 0;
        }

        throw RMDBError("类型不一致");
    }

    Value add(const Value &rhs) const {
        if (!checkType(type, rhs.type)) {
            throw RMDBError("类型不一致");
        }

        Value result;
        switch (type) {
            case TYPE_INT:
                result.set_int(int_val + rhs.int_val);
                break;
            case TYPE_FLOAT:
                result.set_float(float_val + rhs.float_val);
                break;
        }
        return result;
    }
    bool operator==(const Value& other) const {
        if (type != other.type) {
            return false;
        }
        switch (type) {
            case TYPE_INT:
                return int_val == other.int_val;
            case TYPE_FLOAT:
                return float_val == other.float_val;
            case TYPE_STRING:
                return str_val == other.str_val;
            case TYPE_NONE:
                throw InternalError("Unknown type Error");
        }
        return false;
    }
};

struct AggrValue : public Value {
    int count_val = 0;
    bool min_flag = false;
    bool max_flag = false;
    std::string col_name;

    char* data = nullptr;
    size_t length = 0;

    AggrValue(const ColType& t, const char* val, int len) : min_flag(false), max_flag(false), Value(t, val, len), count_val(0) {
    }

  AggrValue(): min_flag(false), max_flag(false), Value(), count_val(0) {
    // 确保数值类型正确初始化为0
    int_val = 0;
    float_val = 0.0f;
  }
  
};

enum CompOp { OP_EQ,
              OP_NE,
              OP_LT,
              OP_GT,
              OP_LE,
              OP_GE };

struct Condition {
    TabCol lhs_col;   // left-hand side column
    CompOp op;        // comparison operator
    bool is_rhs_val;  // true if right-hand side is a value (not a column)
    TabCol rhs_col;   // right-hand side column
    Value rhs_val;    // right-hand side value

    std::shared_ptr<AbstractExecutor> exec;
    std::vector<std::shared_ptr<Value>> values;
    std::shared_ptr<Query> query;
    std::shared_ptr<Plan> plan;

    bool is_agg = false;
    bool is_in = false;
};

struct SetClause {
    TabCol lhs;
    Value rhs;
    bool isColomn;
};

struct AggColumn {
    ast::AggType agg_type;
    TabCol col;
    std::string alias;
};

struct AggColumnMeta {
    ast::AggType agg_type;
    ColMeta col;
    std::string alias;
};

struct HavingCondition : Condition {
    ast::AggType agg_type;
    AggColumnMeta agg_col;
};
