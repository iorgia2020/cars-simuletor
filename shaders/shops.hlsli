// Written by tools/build_signs.py
static const float2 kSignCell = float2(0.25000000, 0.02490234); // of the picture with the names
static const uint kSignColumns = 4, kSigns = 160;
// What each shop sells: 0 goods, 1 food and drink, 2 clothes, 3 books, 4 office, 5 empty
static const uint kSells[160] = {0, 0, 1, 1, 1, 3, 3, 0, 4, 0, 0, 0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 3, 0, 0, 0, 0, 0, 0, 0, 2, 2, 2, 2, 4, 0, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 0, 0, 0, 0, 4, 1, 1, 1, 0, 0, 0, 1, 0, 0, 2, 0, 0, 4, 4, 0, 3, 3, 4, 4, 4, 5, 0, 2, 2, 4, 0, 1, 0, 1, 1, 1, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0, 0, 0, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 2, 2, 2, 2, 2, 2, 4, 4, 4, 4, 4, 4, 4, 4, 0, 0, 0, 0, 4, 0, 4, 4, 4, 4, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 3, 3, 3, 0, 5, 5, 1, 1, 0, 0, 0, 0, 0, 4, 2, 0};
