#pragma once
#include "fake_epd.h"
typedef FakePanel GxEPD2_750_GDEY075T7;
template <class D, int R> using GxEPD2_BW = FakeDisplay<D, R>;
