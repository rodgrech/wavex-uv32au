#include <assert.h>
#include "../src/au_cb.h"

int main(void)
{
    for (uint32_t i = 0; i < 80; i++) {
        uint32_t rx = 47642500u + i * 1250u;
        uint32_t voice = i != 42 &&
                         i != 44 && i != 41 && i != 43 && i != 45;
        assert(au_cb_voice_channel(rx) == voice);
        assert(!au_cb_voice_channel(rx + 1u));
        for (uint32_t j = 0; j < 80; j++) {
            uint32_t tx = 47642500u + j * 1250u;
            assert(au_cb_voice_pair(rx, tx) ==
                   (voice && au_cb_voice_channel(tx) &&
                    (i == j || (i < 16 && j == i + 60))));
        }
    }
    assert(au_cb_emergency(47652500u));
    assert(au_cb_emergency(47727500u));
    assert(!au_cb_emergency(47682500u));
    assert(au_cb_voice_pair(47652500u, 47727500u));
    assert(!au_cb_voice_pair(47642500u, 46256250u));
    assert(!au_cb_voice_pair(43000000u, 47642500u));
}
