#include <iostream>
#include <string>
#include "BinanceParser.h"

int main() {
    LimitOrderBook book;
    FeatureEngine features(&book);
    MarketHandler handler(&book, &features, true, true);
    BinanceParser parser(&handler);
    for (std::string line; std::getline(std::cin, line);) {
        parser.parseMessage(line);
        if (parser.needs_rebootstrap()) parser.reset_sync();
    }
}
