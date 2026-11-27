#pragma once

class Battery {
public:
    bool init();
    bool read_millivolts(int &millivolts);

private:
    void *adc_ = nullptr;
    void *calibration_ = nullptr;
    bool ready_ = false;
};
