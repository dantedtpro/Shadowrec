#pragma once
#include <Geode/Geode.hpp>
#include <chrono>

class VideoCapture {
public:
    static VideoCapture& get();
    void onSwapBuffers();
    void reset();

private:
    VideoCapture() = default;
    void initPBOs(int width, int height);
    void destroyPBOs();

    unsigned int m_pbos[2]{0, 0};
    int m_pboIndex = 0;
    int m_pboWidth = 0;
    int m_pboHeight = 0;
    bool m_pboPrimed = false;

    std::chrono::steady_clock::time_point m_lastFrameTime{};
    double m_accumulator = 0.0;
};
