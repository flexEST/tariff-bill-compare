#include <algorithm>
#include <charconv>
#include <cstdint>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <set>
#include <sstream>
#include <stdexcept>
#include <string>
#include <tuple>
#include <vector>

using Num = std::int64_t;
using Fields = std::vector<std::string>;

void require(bool condition, const std::string& error) {
    if (!condition) throw std::runtime_error(error);
}

Num number(const std::string& value, Num low, Num high) {
    Num n = 0;
    const auto parsed = std::from_chars(value.data(), value.data() + value.size(), n);
    require(parsed.ec == std::errc() && parsed.ptr == value.data() + value.size()
            && n >= low && n <= high, "invalid or out-of-range integer: " + value);
    return n;
}

Num add(Num a, Num b) {
    require(a <= std::numeric_limits<Num>::max() - b, "bill calculation overflow");
    return a + b;
}

std::vector<Fields> rows(const std::string& path) {
    std::ifstream file(path);
    require(static_cast<bool>(file), "cannot open " + path);
    std::vector<Fields> result;
    std::string line;
    while (std::getline(file, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        if (line.empty() || line.front() == '#') continue;
        Fields fields;
        std::size_t start = 0;
        while (true) {
            auto end = line.find(',', start);
            fields.push_back(line.substr(start, end - start));
            if (end == std::string::npos) break;
            start = end + 1;
        }
        result.push_back(fields);
    }
    require(!file.bad(), "read failed: " + path);
    require(!result.empty(), "no data: " + path);
    return result;
}

struct Meter { Num begin, end, wh; };
std::vector<Meter> meters(const std::string& path) {
    auto file = rows(path);
    require(file[0] == Fields{"utc_start_minute", "duration_minutes", "wh"},
            "invalid meter CSV header");
    std::vector<Meter> result;
    for (std::size_t i = 1; i < file.size(); ++i) {
        const auto& f = file[i];
        require(f.size() == 3, "meter row must contain three fields");
        Num begin = number(f[0], 0, 1000000000);
        result.push_back({begin, begin + number(f[1], 1, 1440), number(f[2], 0, 1000000000)});
    }
    require(!result.empty(), "no meter intervals");
    std::sort(result.begin(), result.end(), [](auto a, auto b) { return a.begin < b.begin; });
    for (std::size_t i = 1; i < result.size(); ++i)
        require(result[i - 1].end <= result[i].begin, "overlapping or duplicate meter intervals");
    return result;
}

struct Band { Num begin, end, rate, wh = 0, cost = 0; };
struct Plan { std::string name; Num fee; std::vector<Band> bands; };
Plan plan(const std::string& path) {
    auto file = rows(path);
    require(file.size() >= 3 && file[0].size() == 3 && file[0][0] == "plan"
            && file[1] == Fields{"local_start_minute", "local_end_minute", "micro_per_kwh"},
            "invalid tariff header: " + path);
    require(file[0][1].find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-_")
            == std::string::npos && !file[0][1].empty(), "invalid plan name");
    Plan result{file[0][1], number(file[0][2], 0, 1000000000000LL), {}};
    for (std::size_t i = 2; i < file.size(); ++i) {
        const auto& f = file[i];
        require(f.size() == 3, "tariff row must contain three fields");
        Band b{number(f[0], 0, 1439), number(f[1], 1, 1440), number(f[2], 0, 1000000000)};
        require(b.begin < b.end, "tariff band must have positive length");
        result.bands.push_back(b);
    }
    std::sort(result.bands.begin(), result.bands.end(), [](auto a, auto b) { return a.begin < b.begin; });
    Num end = 0;
    for (auto b : result.bands) {
        require(b.begin == end, "tariff bands must cover the local day without gaps or overlap");
        end = b.end;
    }
    require(end == 1440, "tariff bands must end at minute 1440");
    return result;
}

std::string amount(Num nanos) {
    std::ostringstream out;
    out << nanos / 1000000000 << '.' << std::setw(9) << std::setfill('0') << nanos % 1000000000;
    return out.str();
}

Num evaluate(Plan& p, const std::vector<Meter>& readings, Num offset) {
    Num total = p.fee * 1000;
    for (auto r : readings) {
        Num start = ((r.begin + offset) % 1440 + 1440) % 1440;
        Num left = r.end - r.begin;
        // An interval crossing boundaries can be priced exactly only if every
        // crossed band charges the same rate (or the interval uses zero Wh).
        auto at = [&](Num minute) {
            return std::lower_bound(p.bands.begin(), p.bands.end(), minute,
                                    [](auto b, Num m) { return b.end <= m; });
        };
        auto first = at(start);
        auto current = first;
        Num position = start;
        while (left > 0) {
            require(r.wh == 0 || current->rate == first->rate,
                    p.name + ": meter interval at UTC minute " + std::to_string(r.begin)
                    + " crosses different rates; provide smaller meter intervals");
            left -= std::min(left, current->end - position);
            position = current->end % 1440;
            current = at(position);
        }
        Num cost = first->rate * r.wh;
        first->wh = add(first->wh, r.wh);
        first->cost = add(first->cost, cost);
        total = add(total, cost);
    }
    return total;
}

int main(int argc, char** argv) {
    try {
        require(argc >= 5, "usage: tariff OFFSET_MINUTES METER.csv PLAN1.csv PLAN2.csv [PLAN3.csv ...]");
        Num offset = number(argv[1], -840, 840);
        auto readings = meters(argv[2]);
        Num observed = 0, energy = 0;
        for (auto r : readings) {
            observed += r.end - r.begin;
            energy = add(energy, r.wh);
        }
        std::vector<std::pair<Num, Plan>> bills;
        std::set<std::string> names;
        for (int i = 3; i < argc; ++i) {
            auto p = plan(argv[i]);
            require(names.insert(p.name).second, "duplicate plan name: " + p.name);
            const auto total = evaluate(p, readings, offset);
            bills.push_back({total, p});
        }
        std::sort(bills.begin(), bills.end(), [](const auto& a, const auto& b) {
            return std::tie(a.first, a.second.name) < std::tie(b.first, b.second.name);
        });
        std::cout << "energy_wh=" << energy << " observed_minutes=" << observed
                  << " gap_minutes=" << readings.back().end - readings.front().begin - observed << '\n';
        for (const auto& [total, p] : bills) {
            std::cout << p.name << " total=" << amount(total) << " fixed=" << amount(p.fee * 1000)
                      << " more_than_best=" << amount(total - bills.front().first) << '\n';
            for (auto b : p.bands)
                std::cout << "  " << b.begin << "-" << b.end << " start_band_wh=" << b.wh
                          << " cost=" << amount(b.cost) << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << "error: " << e.what() << '\n';
        return 1;
    }
}
