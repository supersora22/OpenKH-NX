#include "game.h"

#ifdef __SWITCH2__
bool nx2 = true;
#else
bool nx2 = false;
#endif

const std::vector<Game>& games() {
    static const std::vector<Game> all = {
        {"bbs", "Birth by Sleep", 4, 3700, {"bbs_first", "bbs_second", "bbs_third", "bbs_fourth"}},
        {"kh1", "Kingdom Hearts", 1, 5910, {"kh1_first", "kh1_second", "kh1_third", "kh1_fourth", "kh1_fifth"}},
        {"kh2", "Kingdom Hearts II", 3, 9060, {"kh2_first", "kh2_second", "kh2_third", "kh2_fourth", "kh2_fifth", "kh2_sixth"}},
    };
    return all;
}

const Game* findGame(const std::string& id) {
    for (auto& g : games()) if (id == g.id) return &g;
    return nullptr;
}
