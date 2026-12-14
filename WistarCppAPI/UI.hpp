//
// Created by omerkerim on 10.08.2026.
//

#ifndef WISTAROS_2_UI_H
#define WISTAROS_2_UI_H

#include <functional>

struct Windowinfo {
    int width;
    int height;
    const char* title;
    Color color;
    int x;
    int y;
    uint32_t bpp;
};
struct Vec2 {
    int x;
    int y;
};
struct Triangle {
    Vec2 p1;
    Vec2 p2;
    Vec2 p3;
    Color color;
};
struct Circleinfo {
    Vec2 center;
    int radius;
    Color color;
};
struct Buttoninfo {
    int width;
    int height;
    const char* text;
    int x;
    int y;
    Color color;
};

struct TextBoxinfo {
    int width;
    int height;
    const char* placeholder;
    int x;
    int y;
    Color bgColor;
    Color textColor;
    int maxLength;
};

struct CheckBoxinfo {
    int size;
    const char* label;
    int x;
    int y;
    bool checked;
    Color color;
};

struct Sliderinfo {
    int width;
    int height;
    int x;
    int y;
    int minValue;
    int maxValue;
    int currentValue;
    Color color;
};

struct ProgressBarinfo {
    int width;
    int height;
    int x;
    int y;
    int value;
    int maxValue;
    Color fillColor;
    Color bgColor;
};
typedef struct Text {
    int width;
    int height;
    const char* text;
    int x;
    int y;
};
struct Color {
    uint8_t r;
    uint8_t g;
    uint8_t b;
    
    static Color RGB(uint8_t red, uint8_t green, uint8_t blue) {
        return Color{red, green, blue};
    }
    
    static Color Red() { return Color{255, 0, 0}; }
    static Color Green() { return Color{0, 255, 0}; }
    static Color Blue() { return Color{0, 0, 255}; }
    static Color White() { return Color{255, 255, 255}; }
    static Color Black() { return Color{0, 0, 0}; }
    static Color Gray() { return Color{128, 128, 128}; }
    static Color Yellow() { return Color{255, 255, 0}; }
    static Color Cyan() { return Color{0, 255, 255}; }
    static Color Magenta() { return Color{255, 0, 255}; }
};
struct Rectangle {
    int x;
    int y;
    int width;
    int height;
    Color color;
};
namespace Wistar {

    class Window {
    public:
        Window(Windowinfo* window);
        ~Window();
        void show();
        void hide();
        void move(int x, int y);
        void resize(int width, int height);
        void setDraggable(bool draggable);
        bool isDraggable() const;
        void handleMousePress(int x, int y);
        void handleMouseDrag(int x, int y);
        void handleMouseRelease();
    private:
        struct gui_window* m_window;
        bool m_draggable;
        bool m_dragging;
        int m_dragOffsetX;
        int m_dragOffsetY;
    };
   class Button {
   public:
       Button(Buttoninfo* button);
       ~Button();
       void show();
       void setOnClick(void (*callback)());
       void setOnClick(std::function<void()> callback);
       void setEnabled(bool enabled);
       bool isEnabled() const;
       void setPosition(int x, int y);
   private:
       struct gui_button* m_button;
       std::function<void()> m_callback;
   };
    class Label {
    public:
        Label(Text* label);
        ~Label();
        void show();
        void setText(const char* text);
        void setPosition(int x, int y);
    private:
        struct gui_label* m_label;
    };

    class TextBox {
    public:
        TextBox(TextBoxinfo* textbox);
        ~TextBox();
        void show();
        const char* getText() const;
        void setText(const char* text);
        void clear();
        void setOnTextChanged(std::function<void(const char*)> callback);
        void handleKey(char key);
    private:
        TextBoxinfo m_info;
        char m_buffer[256];
        int m_length;
        std::function<void(const char*)> m_callback;
    };

    class CheckBox {
    public:
        CheckBox(CheckBoxinfo* checkbox);
        ~CheckBox();
        void show();
        bool isChecked() const;
        void setChecked(bool checked);
        void toggle();
        void setOnChanged(std::function<void(bool)> callback);
        void handleMouseClick(int x, int y);
    private:
        CheckBoxinfo m_info;
        std::function<void(bool)> m_callback;
    };

    class Slider {
    public:
        Slider(Sliderinfo* slider);
        ~Slider();
        void show();
        int getValue() const;
        void setValue(int value);
        void setOnValueChanged(std::function<void(int)> callback);
        void handleMouseDrag(int x, int y);
    private:
        Sliderinfo m_info;
        std::function<void(int)> m_callback;
    };

    class ProgressBar {
    public:
        ProgressBar(ProgressBarinfo* progress);
        ~ProgressBar();
        void show();
        int getValue() const;
        void setValue(int value);
        void setMaxValue(int max);
        void increment(int amount = 1);
    private:
        ProgressBarinfo m_info;
    };

    class Timer {
    public:
        Timer();
        ~Timer();
        void start();
        void stop();
        void reset();
        uint64_t getElapsedMilliseconds() const;
        bool isRunning() const;
        void setOnTimeout(std::function<void()> callback, uint64_t milliseconds);
        void update();
    private:
        uint64_t m_startTime;
        uint64_t m_elapsedTime;
        bool m_running;
        uint64_t m_timeoutMs;
        std::function<void()> m_timeoutCallback;
        uint64_t m_lastCheckTime;
    };
    class Event {
    public:
        class MouseEvent {
        public:
            void RightClick();
            void LeftClick();
            void MiddleClick();
        };
        class KeyboardEvent {
        public:
            void keypressed();
            void keydown();
            void keyup();
        };
    };
    class Object {
    public:
        class Triangle2d {
        public:
            Triangle2d(Triangle* triangle);
            ~Triangle2d();
            void show();
        private:
            Triangle m_triangle;
        };
        class Circle2d {
        public:
            Circle2d(Circleinfo* circle);
            ~Circle2d();
            void show();
        private:
            Circleinfo m_circle;
        };
        class Rectangle2d {
        public:
            Rectangle2d(Rectangle* rectangle);
            ~Rectangle2d();
            void show();
        private:
            Rectangle m_rectangle;
        };
    };
}



#endif //WISTAROS_2_UI_H
