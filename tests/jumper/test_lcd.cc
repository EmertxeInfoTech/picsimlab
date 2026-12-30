// The cursor of an LCD stays in its memory. Build, with -fsanitize=address:
// g++ -std=c++17 -I<folder that has picsim/> tests/jumper/test_lcd.cc src/devices/lcd_hd44780.cc (with the board library, or -Wl,-undefined,dynamic_lookup on a Mac)
#include <stdio.h>
#include <string.h>
#include "../../src/devices/lcd_hd44780.h"

int main(void) {
    static lcd_t lcd;
    lcd_rst(&lcd);
    lcd_cmd(&lcd, 0x38);  // 8 bits, 2 lines
    lcd_cmd(&lcd, 0x0C);
    lcd_cmd(&lcd, 0x01);
    lcd_cmd(&lcd, 0x10);  // the cursor goes left from the first place
    lcd_data(&lcd, 'A');
    bool good = lcd.ddram_char[DDRMAX - 1] == 'A' && lcd.addr_counter == 0;
    lcd_cmd(&lcd, 0x80 | 0x67);  // the last place
    lcd_cmd(&lcd, 0x14);         // and right
    lcd_data(&lcd, 'B');
    good = good && lcd.ddram_char[0] == 'B' && lcd.addr_counter == 1;
    printf(good ? "test_lcd: all passed\n" : "test_lcd: FAILED\n");
    return good ? 0 : 1;
}
