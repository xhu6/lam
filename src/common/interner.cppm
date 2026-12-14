export module lam.interner;

import std;

namespace lam::interner {

export using NameID = std::size_t;

export inline constexpr NameID invalid_id = std::numeric_limits<NameID>::max();

namespace {

class NameTable {
  // Deque keeps references (std::string_view) stable
  std::deque<std::string> names;
  std::unordered_map<std::string_view, NameID> ids;

public:
  NameID intern(std::string_view name) {
    if (auto it = ids.find(name); it != ids.end())
      return it->second;

    names.emplace_back(name);
    const auto id = names.size() - 1;
    ids.emplace(names.back(), id);

    return id;
  }

  std::string_view lookup(NameID id) const { return names[id]; }
};

NameTable &name_table() {
  static NameTable table;
  return table;
}

} // namespace

export NameID intern_name(std::string_view name) { return name_table().intern(name); }

export std::string_view name_of(NameID id) { return name_table().lookup(id); }

} // namespace lam::interner
