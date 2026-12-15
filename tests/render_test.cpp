#include "render/text.hpp"

#include <cassert>
#include <string>

int main() {
    std::string empty;
    assert(!Hypro::eraseLastCodepoint(empty));
    assert(empty.empty());

    std::string ascii = "abc";
    assert(Hypro::eraseLastCodepoint(ascii));
    assert(ascii == "ab");
    assert(Hypro::eraseLastCodepoint(ascii));
    assert(ascii == "a");
    assert(Hypro::eraseLastCodepoint(ascii));
    assert(ascii.empty());
    assert(!Hypro::eraseLastCodepoint(ascii));

    std::string utf8 = "a\xC3\xA9\xE2\x82\xAC";
    assert(Hypro::eraseLastCodepoint(utf8));
    assert(utf8 == "a\xC3\xA9");
    assert(Hypro::eraseLastCodepoint(utf8));
    assert(utf8 == "a");
    assert(Hypro::eraseLastCodepoint(utf8));
    assert(utf8.empty());

    return 0;
}
