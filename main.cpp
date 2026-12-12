// 恶魔轮盘赌 · 人机对战（含道具系统）
// 单文件 C++17 控制台游戏，编译：g++ -std=c++17 -O2 -Wall -Wextra main.cpp -o DemonRoulette.exe

#include <algorithm>
#include <cctype>
#include <iomanip>
#include <iostream>
#include <map>
#include <optional>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <windows.h>
#endif

using namespace std;

enum class Bullet { Live, Blank };

enum class Item {
    Magnifier = 0,  // 透视镜片：查看当前弹种
    Skip,           // 跳过回合
    Cuffs,          // 束缚带：限制对手操作
    Medkit,         // 急救包：恢复生命
    Defuse,         // 拆弹钳：移除当前子弹
    Inverter,       // 逆变器：反转当前弹种
    Count
};

static const vector<string> ITEM_NAMES = {
    "透视镜片", "跳过回合", "束缚带", "急救包", "拆弹钳", "逆变器"
};

static const vector<string> ITEM_DESC = {
    "查看当前弹种，不占回合",
    "跳过本次开枪，弹仓保持不变",
    "强制对手自射一次；若为空弹则保留回合但束缚解除",
    "恢复 1 点生命（不超过上限），不占回合",
    "安全移除当前一发子弹，不占回合",
    "将当前弹种反转（实弹 ↔ 空弹），不占回合"
};

static string bulletName(Bullet b) {
    return b == Bullet::Live ? "实弹" : "空弹";
}

static string trim(const string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

static string lower(string s) {
    for (char& c : s) c = static_cast<char>(tolower(static_cast<unsigned char>(c)));
    return s;
}

struct Actor {
    int hp = 4;
    int maxHp = 4;
    map<Item, int> items;
    bool forcedSelf = false;   // 本回合必须朝自己开枪
    bool blockedItems = false; // 本回合不能使用道具
    optional<Bullet> known;    // 是否已知当前弹种
};

class Game {
public:
    Game() : rng(createSeed()) {}

    void run() {
#ifdef _WIN32
        SetConsoleOutputCP(CP_UTF8);
        SetConsoleCP(CP_UTF8);
#endif
        try {
            showRules();
            while (true) {
                reset();
                play();
                if (!askYesNo("是否再来一局？")) break;
            }
            cout << "\n感谢游玩，再见！\n";
        } catch (const exception&) {
            cout << "\n检测到输入结束，游戏退出。\n";
        }
    }

private:
    mt19937 rng;
    Actor player;
    Actor ai;
    vector<Bullet> chamber;
    size_t pos = 0;
    int magazineNo = 0;
    bool playerTurn = true;
    bool over = false;

    static unsigned createSeed() {
        random_device rd;
        return rd();
    }

    void reset() {
        player = Actor{};
        ai = Actor{};

        player.items = {
            {Item::Magnifier, 2}, {Item::Skip, 1},    {Item::Cuffs, 1},
            {Item::Medkit, 1},    {Item::Defuse, 1},  {Item::Inverter, 1}
        };
        ai.items = {
            {Item::Magnifier, 1}, {Item::Skip, 1},   {Item::Cuffs, 1},
            {Item::Medkit, 1},    {Item::Defuse, 0}, {Item::Inverter, 1}
        };

        chamber.clear();
        pos = 0;
        magazineNo = 0;
        playerTurn = true;
        over = false;
        reload();
    }

    void reload() {
        uniform_int_distribution<int> totalDist(4, 6);
        int total = totalDist(rng);
        uniform_int_distribution<int> liveDist(1, total - 1);
        int live = liveDist(rng);

        chamber.assign(live, Bullet::Live);
        chamber.insert(chamber.end(), total - live, Bullet::Blank);
        shuffle(chamber.begin(), chamber.end(), rng);

        pos = 0;
        player.known.reset();
        ai.known.reset();
        ++magazineNo;
        cout << "\n【装填】第 " << magazineNo << " 个弹仓：共 " << total
             << " 发（实弹 " << live << " / 空弹 " << (total - live)
             << "），顺序未知。\n";
    }

    void ensureChamber() {
        if (chamber.empty() || pos >= chamber.size()) reload();
    }

    pair<int, int> remaining() const {
        int live = 0, blank = 0;
        for (size_t i = pos; i < chamber.size(); ++i) {
            if (chamber[i] == Bullet::Live) ++live;
            else ++blank;
        }
        return {live, blank};
    }

    double liveProbability(const Actor& a) const {
        if (a.known) return *a.known == Bullet::Live ? 1.0 : 0.0;
        auto [live, blank] = remaining();
        int total = live + blank;
        return total == 0 ? 0.0 : static_cast<double>(live) / total;
    }

    bool has(const Actor& a, Item it) const {
        auto f = a.items.find(it);
        return f != a.items.end() && f->second > 0;
    }

    void spend(Actor& a, Item it) {
        --a.items[it];
    }

    string hpBar(int hp, int maxHp) const {
        string s;
        for (int i = 0; i < maxHp; ++i) s += (i < hp ? "■" : "□");
        return s + " (" + to_string(hp) + "/" + to_string(maxHp) + ")";
    }

    void showRules() const {
        cout << "\n============================================================\n";
        cout << "            恶魔轮盘赌 · 人机对战（道具版）\n";
        cout << "============================================================\n";
        cout << "规则说明：\n";
        cout << "  1. 每个弹仓随机装填 4~6 发子弹，至少 1 发实弹、1 发空弹；\n";
        cout << "     弹仓打空后自动装填新弹仓，双方生命值保留。\n";
        cout << "  2. 朝自己开枪：空弹无伤害且【保留回合】，可继续行动；\n";
        cout << "     实弹扣 1 点生命并交换回合。朝对手开枪无论结果都交换回合。\n";
        cout << "  3. 探明当前是空弹时，朝自己开枪可“消耗空弹并连动”，\n";
        cout << "     让对手面对更高的实弹概率；必要时也可用逆变器转成实弹攻击。\n";
        cout << "  4. 道具除“跳过回合”外均不占用回合；自己的回合内可连续使用。\n";
        cout << "     束缚带只强制【一次】自射；若该枪为空弹，束缚随即解除但保留回合。\n";
        cout << "  5. 输入 0 开枪，1~6 使用道具，V 查看状态，H 查看规则，R 重开。\n";
        cout << "  6. 生命归零判负。电脑按期望伤害评分做确定性决策，并公开评分理由。\n";
        cout << "============================================================\n";
    }

    void showStatus() const {
        auto [live, blank] = remaining();
        int aiTotal = 0;
        for (const auto& kv : ai.items) aiTotal += kv.second;

        cout << "\n------------------------------------------------------------\n";
        cout << "弹仓 #" << magazineNo << " | 当前第 " << (pos + 1) << "/"
             << chamber.size() << " 发\n";
        cout << "剩余弹药：" << (live + blank) << " 发（实弹 " << live
             << " / 空弹 " << blank << "，顺序未知）\n";
        cout << "你的生命：" << hpBar(player.hp, player.maxHp)
             << "    电脑生命：" << hpBar(ai.hp, ai.maxHp) << "\n";
        cout << "你已知当前弹种："
             << (player.known ? bulletName(*player.known) : "未知")
             << "    电脑情报：" << (ai.known ? "已探明" : "未知") << "\n";

        cout << "你的道具：";
        for (int i = 0; i < static_cast<int>(Item::Count); ++i) {
            Item it = static_cast<Item>(i);
            auto f = player.items.find(it);
            int cnt = (f == player.items.end()) ? 0 : f->second;
            cout << "[" << (i + 1) << "]" << ITEM_NAMES[i] << "x" << cnt << "  ";
        }
        cout << "\n电脑道具：共 " << aiTotal << " 件（类型未知）\n";

        if (player.forcedSelf || player.blockedItems)
            cout << "你的状态：被束缚（必须自射一次；空弹则保留回合并解除束缚）\n";
        if (ai.forcedSelf || ai.blockedItems)
            cout << "电脑状态：被束缚（必须自射一次；空弹则保留回合并解除束缚）\n";
        cout << "------------------------------------------------------------\n";
    }

    string readTrimmed(const string& prompt) const {
        cout << prompt;
        string line;
        if (!getline(cin, line)) throw runtime_error("EOF");
        return trim(line);
    }

    int readInt(const string& prompt, int lo, int hi) const {
        while (true) {
            string s = readTrimmed(prompt);
            try {
                size_t idx = 0;
                int v = stoi(s, &idx);
                if (idx == s.size() && v >= lo && v <= hi) return v;
            } catch (...) {
                // 继续提示
            }
            cout << "输入无效，请输入 " << lo << " ~ " << hi << " 的整数。\n";
        }
    }

    bool askYesNo(const string& prompt) const {
        while (true) {
            string s = lower(readTrimmed(prompt + "（Y/N）："));
            if (s == "y" || s == "yes") return true;
            if (s == "n" || s == "no") return false;
            cout << "输入无效，请输入 Y 或 N。\n";
        }
    }

    bool applyItem(Actor& user, Actor& other, Item it, bool& skipped, bool isPlayer) {
        int idx = static_cast<int>(it);
        string who = isPlayer ? "你" : "电脑";
        string otherName = isPlayer ? "电脑" : "你";

        if (!has(user, it)) {
            if (isPlayer) cout << "你没有这件道具，请重新选择。\n";
            return false;
        }

        switch (it) {
            case Item::Magnifier:
                if (user.known) {
                    if (isPlayer) cout << "你已经知道当前弹种了，无需重复使用。\n";
                    return false;
                }
                user.known = chamber[pos];
                spend(user, it);
                cout << "\n【道具】" << who << "使用了「" << ITEM_NAMES[idx]
                     << "」：当前弹种是【" << bulletName(chamber[pos]) << "】。\n";
                return true;

            case Item::Skip:
                spend(user, it);
                skipped = true;
                cout << "\n【道具】" << who << "使用了「" << ITEM_NAMES[idx]
                     << "」，跳过本次开枪，弹仓不变。\n";
                return true;

            case Item::Cuffs:
                if (other.forcedSelf) {
                    if (isPlayer) cout << "对手已经被束缚，无需重复使用。\n";
                    return false;
                }
                spend(user, it);
                other.forcedSelf = true;
                other.blockedItems = true;
                cout << "\n【道具】" << who << "使用了「" << ITEM_NAMES[idx]
                     << "」：" << otherName << "必须朝自己开枪一次；若为空弹则保留回合，束缚解除！\n";
                return true;

            case Item::Medkit:
                if (user.hp >= user.maxHp) {
                    if (isPlayer) cout << "生命已满，无需使用急救包。\n";
                    return false;
                }
                spend(user, it);
                ++user.hp;
                cout << "\n【道具】" << who << "使用了「" << ITEM_NAMES[idx]
                     << "」，恢复 1 点生命。\n";
                return true;

            case Item::Defuse: {
                Bullet removed = chamber[pos];
                spend(user, it);
                chamber.erase(chamber.begin() + static_cast<long>(pos));
                player.known.reset();
                ai.known.reset();
                cout << "\n【道具】" << who << "使用了「" << ITEM_NAMES[idx]
                     << "」，安全移除了 1 发【" << bulletName(removed) << "】。\n";
                return true;
            }

            case Item::Inverter:
                spend(user, it);
                chamber[pos] = (chamber[pos] == Bullet::Live) ? Bullet::Blank : Bullet::Live;
                if (player.known)
                    player.known = (*player.known == Bullet::Live) ? Bullet::Blank : Bullet::Live;
                if (ai.known)
                    ai.known = (*ai.known == Bullet::Live) ? Bullet::Blank : Bullet::Live;
                cout << "\n【道具】" << who << "使用了「" << ITEM_NAMES[idx]
                     << "」，当前弹种已反转（你不必知道具体结果）。\n";
                return true;

            default:
                return false;
        }
    }

    // 返回 true 表示射手保留回合（仅“朝自己开枪且为空弹”时成立）
    bool doShot(Actor& target, Bullet b, const string& shooterName,
                const string& targetName, bool selfShot) {
        cout << "\n【开枪】" << shooterName << "选择朝" << targetName << "扣下扳机……\n";
        bool keepTurn = false;
        if (b == Bullet::Live) {
            target.hp = max(0, target.hp - 1);
            cout << "砰！实弹命中！" << targetName << "失去 1 点生命，回合交换。\n";
        } else {
            cout << "咔哒——空弹，安全通过。";
            if (selfShot) {
                cout << "自射空弹，保留回合！\n";
                keepTurn = true;
            } else {
                cout << "回合交换。\n";
            }
        }
        player.known.reset();
        ai.known.reset();
        ++pos;
        return keepTurn;
    }

    // 电脑的确定性评分：伤害权重随双方生命变化，保留回合也有固定价值
    double selfDamageWeight(int hp) const {
        return 10.0 + (player.maxHp - hp) * 3.0;  // 自己越濒死，自伤代价越高
    }

    double oppDamageWeight(int hp) const {
        return 10.0 + (ai.maxHp - hp) * 2.0;      // 对手越濒死，击伤收益越高
    }

    double keepTurnValue() const {
        double v = 2.0 + (player.hp - ai.hp) * 0.5;  // 落后时更想保留回合
        return max(0.5, v);
    }

    struct ShotEval {
        bool selfShot;
        double p;
        double selfEV;
        double oppEV;
    };

    ShotEval evaluateShot() const {
        double p = liveProbability(ai);
        double selfEV = p * (-selfDamageWeight(ai.hp)) + (1.0 - p) * keepTurnValue();
        double oppEV = p * oppDamageWeight(player.hp);
        return {selfEV > oppEV + 0.05, p, selfEV, oppEV};
    }

    void clearTurnFlags(Actor& a) {
        a.forcedSelf = false;
        a.blockedItems = false;
    }

    // 电脑道具阶段：按固定优先级执行，不引入任何随机分支
    bool aiItemPhase() {
        ensureChamber();
        bool skipped = false;

        // 1. 急救：生命 <= 2 且确实有伤
        if (ai.hp <= 2 && ai.hp < ai.maxHp && has(ai, Item::Medkit)) {
            cout << "电脑分析：我方生命 <= 2，使用急救包。\n";
            applyItem(ai, player, Item::Medkit, skipped, false);
        }

        // 2. 透视：当前未知且仍有两类子弹，信息价值最高
        auto [live, blank] = remaining();
        if (!ai.known && live > 0 && blank > 0 && has(ai, Item::Magnifier)) {
            cout << "电脑分析：弹种未知且实弹/空弹并存，使用透视镜片。\n";
            applyItem(ai, player, Item::Magnifier, skipped, false);
        }

        // 3. 拆弹：已知实弹、自己濒死且后续实弹仍多
        if (ai.known && *ai.known == Bullet::Live && ai.hp == 1 && has(ai, Item::Defuse)) {
            auto [l, b] = remaining();
            if (l >= 2) {
                cout << "电脑分析：当前实弹且后续仍有 " << (l - 1)
                     << " 发实弹，我方仅剩 1 血，拆弹降风险。\n";
                applyItem(ai, player, Item::Defuse, skipped, false);
                ensureChamber();
            }
        }

        auto [live2, blank2] = remaining();
        double p = liveProbability(ai);

        // 4. 逆变器：已知空弹时，比较“立刻转成实弹攻击”与“自射空弹连动”
        if (ai.known && *ai.known == Bullet::Blank && has(ai, Item::Inverter)) {
            double pNext = (live2 + blank2 > 1)
                ? static_cast<double>(live2) / (live2 + blank2 - 1) : 0.0;
            bool finishNow = (player.hp <= 2);
            bool futurePressure = (pNext >= 0.5);
            if (finishNow || !futurePressure) {
                cout << "电脑分析：当前空弹，但转成实弹的即时收益更高，使用逆变器。\n";
                applyItem(ai, player, Item::Inverter, skipped, false);
                p = liveProbability(ai);
            } else {
                cout << "电脑分析：当前空弹且后续实弹概率高，保留空弹自射连动，不用逆变器。\n";
            }
        }

        // 5. 束缚带：你濒危且实弹概率不低时，逼你承担高风险自射
        if (!ai.known && has(ai, Item::Cuffs) && player.hp <= 2 && p >= 0.4) {
            cout << "电脑分析：你生命 <= 2 且实弹概率 >= 40%，使用束缚带逼你自射。\n";
            applyItem(ai, player, Item::Cuffs, skipped, false);
        }

        // 6. 跳过：我方濒死、你健康且实弹概率极高时，把危险弹留给你
        if (!ai.known && has(ai, Item::Skip) && p >= 0.7 && ai.hp <= 1 && player.hp >= 3) {
            cout << "电脑分析：实弹概率 >= 70% 且我方仅剩 1 血，跳过回合把风险留给你。\n";
            applyItem(ai, player, Item::Skip, skipped, false);
        }

        return skipped;
    }

    bool playerTurnFlow() {
        cout << "\n===== 你的回合 =====";
        bool keepTurn = true;

        while (keepTurn) {
            // 束缚带只强制一次自射；空弹时保留回合但束缚随即解除
            if (player.forcedSelf) {
                showStatus();
                cout << "\n>>> 你被束缚：必须朝自己开枪一次，不能使用道具。\n";
                ensureChamber();
                Bullet b = chamber[pos];
                keepTurn = doShot(player, b, "你", "自己", true);
                clearTurnFlags(player);
                if (keepTurn) cout << "空弹自射，你继续行动！\n";
                else cout << "实弹自射，你的回合结束。\n";
                continue;
            }

            bool skipped = false;
            while (!skipped && keepTurn) {
                showStatus();
                string s = readTrimmed(
                    "\n请选择：0=开枪  1~6=使用道具  V=查看状态  H=规则说明  R=重新开始：");
                string low = lower(s);

                if (low == "h") {
                    showRules();
                    continue;
                }
                if (low == "v") {
                    showStatus();
                    continue;
                }
                if (low == "r") {
                    if (askYesNo("确定重新开始吗？当前进度将丢失")) {
                        reset();
                        cout << "已重新开始，下面是新的对局。\n";
                        return true;  // reset 已设定为玩家先手，不再切换回合
                    }
                    continue;
                }

                int choice;
                try {
                    size_t idx = 0;
                    choice = stoi(s, &idx);
                    if (idx != s.size() || choice < 0 || choice > 6) throw runtime_error("bad");
                } catch (...) {
                    cout << "输入无效，请输入 0~6 的数字，或 V / H / R。\n";
                    continue;
                }

                if (choice == 0) break;

                if (player.blockedItems) {
                    cout << "你被束缚，这次不能用道具！\n";
                    continue;
                }

                Item it = static_cast<Item>(choice - 1);
                applyItem(player, ai, it, skipped, true);
                ensureChamber();  // 拆弹钳可能移除最后一发，立即补仓
            }

            if (skipped) {
                clearTurnFlags(player);
                return false;
            }
            if (!keepTurn) break;

            ensureChamber();
            int target = readInt("选择开枪目标：1=朝自己，2=朝电脑：", 1, 2);
            Bullet b = chamber[pos];
            if (target == 1) keepTurn = doShot(player, b, "你", "自己", true);
            else keepTurn = doShot(ai, b, "你", "电脑", false);
            clearTurnFlags(player);
        }
        return false;
    }

    bool aiTurnFlow() {
        cout << "\n===== 电脑回合 =====";
        bool keepTurn = true;

        while (keepTurn) {
            ensureChamber();

            // 束缚带只强制一次自射；空弹时保留回合但束缚解除
            if (ai.forcedSelf) {
                cout << "\n电脑被束缚，必须朝自己开枪一次，不能使用道具。\n";
                Bullet b = chamber[pos];
                keepTurn = doShot(ai, b, "电脑", "自己", true);
                clearTurnFlags(ai);
                if (keepTurn) cout << "电脑自射空弹，继续行动！\n";
                else cout << "电脑自射实弹，回合结束。\n";
                continue;
            }

            bool skipped = aiItemPhase();
            if (skipped) {
                clearTurnFlags(ai);
                return false;
            }

            ensureChamber();
            ShotEval ev = evaluateShot();
            auto [live, blank] = remaining();
            cout << fixed << setprecision(1);
            cout << "\n电脑评分：实弹概率 " << (ev.p * 100.0) << "%（实弹 " << live
                 << " / 空弹 " << blank << "），自射期望 " << ev.selfEV
                 << "，射你期望 " << ev.oppEV << "\n";

            Bullet b = chamber[pos];
            if (ev.selfShot) {
                cout << "评分结论：自射期望更高 → 朝自己开枪。\n";
                keepTurn = doShot(ai, b, "电脑", "自己", true);
            } else {
                cout << "评分结论：射你期望更高 → 朝你开枪。\n";
                keepTurn = doShot(player, b, "电脑", "你", false);
            }
            clearTurnFlags(ai);
        }
        return false;
    }

    void play() {
        while (!over) {
            ensureChamber();
            bool keepTurn;
            if (playerTurn) {
                keepTurn = playerTurnFlow();
            } else {
                showStatus();
                keepTurn = aiTurnFlow();
            }

            if (player.hp <= 0 || ai.hp <= 0) {
                over = true;
                break;
            }
            if (!keepTurn) playerTurn = !playerTurn;
        }
        showResult();
    }

    void showResult() const {
        cout << "\n============================================================\n";
        if (player.hp <= 0) {
            cout << "你倒下了……电脑获胜！\n";
        } else {
            cout << "电脑倒下了……你获胜！\n";
        }
        cout << "最终生命：你 " << player.hp << " / 电脑 " << ai.hp
             << "；共经历 " << magazineNo << " 个弹仓。\n";
        cout << "============================================================\n";
    }
};

int main() {
    Game game;
    game.run();
    return 0;
}
