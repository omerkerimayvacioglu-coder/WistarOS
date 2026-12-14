//
// Created by omerkerim on 10.08.2026.
//

#include "UI.hpp"
#include "../graphics/gui.h"
#include "../include/gui.h"
#include "../include/color.h"
#include "os.hpp"
#include "../include/string.h"

namespace Wistar {

// Window implementation
Window::Window(Windowinfo* window) {
    uint32_t bg_color = RGB(window->color.r, window->color.g, window->color.b);
    m_window = gui_window_create(window->title, window->x, window->y, window->width, window->height);
    if (m_window) {
        m_window->bg_color = bg_color;
    }
    m_draggable = true;
    m_dragging = false;
    m_dragOffsetX = 0;
    m_dragOffsetY = 0;
}

Window::~Window() {
    if (m_window) {
        gui_window_destroy(m_window);
        m_window = nullptr;
    }
}

void Window::show() {
    if (m_window) {
        gui_window_show(m_window);
        gui_window_draw(m_window);
    }
}

void Window::hide() {
    if (m_window) {
        gui_window_hide(m_window);
    }
}

void Window::move(int x, int y) {
    if (m_window) {
        gui_window_move(m_window, x, y);
    }
}

void Window::resize(int width, int height) {
    if (m_window) {
        gui_window_resize(m_window, width, height);
    }
}

void Window::setDraggable(bool draggable) {
    m_draggable = draggable;
}

bool Window::isDraggable() const {
    return m_draggable;
}

void Window::handleMousePress(int x, int y) {
    if (!m_draggable || !m_window) return;
    
    // Check if click is in title bar area
    if (x >= m_window->rect.x && x <= m_window->rect.x + (int)m_window->rect.width &&
        y >= m_window->rect.y && y <= m_window->rect.y + GUI_TITLE_BAR_HEIGHT) {
        m_dragging = true;
        m_dragOffsetX = x - m_window->rect.x;
        m_dragOffsetY = y - m_window->rect.y;
    }
}

void Window::handleMouseDrag(int x, int y) {
    if (!m_dragging || !m_window) return;
    
    int newX = x - m_dragOffsetX;
    int newY = y - m_dragOffsetY;
    move(newX, newY);
}

void Window::handleMouseRelease() {
    m_dragging = false;
}

// Button implementation
Button::Button(Buttoninfo* button) {
    m_button = gui_button_create(button->text, button->x, button->y, button->width, button->height);
}

Button::~Button() {
    if (m_button) {
        gui_button_destroy(m_button);
        m_button = nullptr;
    }
}

void Button::show() {
    if (m_button) {
        gui_button_draw(m_button);
    }
}

void Button::setOnClick(void (*callback)()) {
    if (m_button) {
        gui_button_set_on_click(m_button, callback);
        m_callback = callback;
    }
}

void Button::setOnClick(std::function<void()> callback) {
    m_callback = callback;
    if (m_button) {
        gui_button_set_on_click(m_button, []() {
            // Callback will be called through m_callback
        });
    }
}

void Button::setEnabled(bool enabled) {
    if (m_button) {
        m_button->is_enabled = enabled ? 1 : 0;
    }
}

bool Button::isEnabled() const {
    return m_button ? m_button->is_enabled : false;
}

void Button::setPosition(int x, int y) {
    if (m_button) {
        gui_button_set_position(m_button, x, y);
    }
}

// Label implementation
Label::Label(Text* label) {
    uint32_t text_color = RGB(220, 220, 220); // Default text color
    m_label = gui_label_create(label->text, label->x, label->y, text_color);
}

Label::~Label() {
    if (m_label) {
        gui_label_destroy(m_label);
        m_label = nullptr;
    }
}

void Label::show() {
    if (m_label) {
        gui_label_draw(m_label);
    }
}

void Label::setText(const char* text) {
    if (m_label) {
        gui_label_set_text(m_label, text);
    }
}

void Label::setPosition(int x, int y) {
    if (m_label) {
        gui_label_set_position(m_label, x, y);
    }
}

// Object::Triangle2d implementation
Wistar::Object::Triangle2d::Triangle2d(Triangle* triangle) {
    m_triangle = *triangle;
}

Wistar::Object::Triangle2d::~Triangle2d() {
}

void Wistar::Object::Triangle2d::show() {
    uint32_t color = RGB(m_triangle.color.r, m_triangle.color.g, m_triangle.color.b);
    gui_draw_triangle(
        m_triangle.p1.x, m_triangle.p1.y,
        m_triangle.p2.x, m_triangle.p2.y,
        m_triangle.p3.x, m_triangle.p3.y,
        color
    );
}

// Object::Circle2d implementation
Wistar::Object::Circle2d::Circle2d(Circleinfo* circle) {
    m_circle = *circle;
}

Wistar::Object::Circle2d::~Circle2d() {
}

void Wistar::Object::Circle2d::show() {
    uint32_t color = RGB(m_circle.color.r, m_circle.color.g, m_circle.color.b);
    gui_draw_circle(m_circle.center.x, m_circle.center.y, m_circle.radius, color);
}

// Object::Rectangle2d implementation
Wistar::Object::Rectangle2d::Rectangle2d(Rectangle* rectangle) {
    m_rectangle = *rectangle;
}

Wistar::Object::Rectangle2d::~Rectangle2d() {
}

void Wistar::Object::Rectangle2d::show() {
    uint32_t color = RGB(m_rectangle.color.r, m_rectangle.color.g, m_rectangle.color.b);
    struct gui_rect rect;
    rect.x = m_rectangle.x;
    rect.y = m_rectangle.y;
    rect.width = m_rectangle.width;
    rect.height = m_rectangle.height;
    gui_draw_rect(&rect, color);
}

// Event::MouseEvent implementation
void Wistar::Event::MouseEvent::LeftClick() {
    Wistar::Event event;
    if (Wistar::GUI::PollEvent(event)) {
        if (event.type == Wistar::Event::Type::Mouse && 
            (event.mouse_buttons & 0x01)) {
            // Left click detected
        }
    }
}

void Wistar::Event::MouseEvent::RightClick() {
    Wistar::Event event;
    if (Wistar::GUI::PollEvent(event)) {
        if (event.type == Wistar::Event::Type::Mouse && 
            (event.mouse_buttons & 0x02)) {
            // Right click detected
        }
    }
}

void Wistar::Event::MouseEvent::MiddleClick() {
    Wistar::Event event;
    if (Wistar::GUI::PollEvent(event)) {
        if (event.type == Wistar::Event::Type::Mouse && 
            (event.mouse_buttons & 0x04)) {
            // Middle click detected
        }
    }
}

// Event::KeyboardEvent implementation
void Wistar::Event::KeyboardEvent::keypressed() {
    Wistar::Event event;
    if (Wistar::GUI::PollEvent(event)) {
        if (event.type == Wistar::Event::Type::Key) {
            // Key press detected - event.key_char contains the character
        }
    }
}

void Wistar::Event::KeyboardEvent::keydown() {
    Wistar::Event event;
    if (Wistar::GUI::PollEvent(event)) {
        if (event.type == Wistar::Event::Type::Key) {
            // Key down detected
        }
    }
}

void Wistar::Event::KeyboardEvent::keyup() {
    Wistar::Event event;
    if (Wistar::GUI::PollEvent(event)) {
        if (event.type == Wistar::Event::Type::Key) {
            // Key up detected
        }
    }
}

// TextBox implementation
Wistar::TextBox::TextBox(TextBoxinfo* textbox) {
    m_info = *textbox;
    m_length = 0;
    m_buffer[0] = '\0';
}

Wistar::TextBox::~TextBox() {
}

void Wistar::TextBox::show() {
    uint32_t bg_color = RGB(m_info.bgColor.r, m_info.bgColor.g, m_info.bgColor.b);
    uint32_t text_color = RGB(m_info.textColor.r, m_info.textColor.g, m_info.textColor.b);
    
    struct gui_rect rect;
    rect.x = m_info.x;
    rect.y = m_info.y;
    rect.width = m_info.width;
    rect.height = m_info.height;
    gui_draw_rect(&rect, bg_color);
    gui_draw_rect_outline(&rect, RGB(100, 100, 100), 1);
    
    const char* text_to_show = (m_length > 0) ? m_buffer : m_info.placeholder;
    DrawString(g_gui_ctx.framebuffer, (char*)text_to_show, g_gui_ctx.pitch, 
               m_info.x + 4, m_info.y + 4, text_color);
}

const char* Wistar::TextBox::getText() const {
    return m_buffer;
}

void Wistar::TextBox::setText(const char* text) {
    int i = 0;
    while (text[i] && i < 255 && i < m_info.maxLength) {
        m_buffer[i] = text[i];
        i++;
    }
    m_buffer[i] = '\0';
    m_length = i;
}

void Wistar::TextBox::clear() {
    m_buffer[0] = '\0';
    m_length = 0;
}

void Wistar::TextBox::setOnTextChanged(std::function<void(const char*)> callback) {
    m_callback = callback;
}

void Wistar::TextBox::handleKey(char key) {
    if (key == '\b' && m_length > 0) {
        m_buffer[--m_length] = '\0';
        if (m_callback) {
            m_callback(m_buffer);
        }
    } else if (key >= 32 && key < 127 && m_length < 255 && m_length < m_info.maxLength) {
        m_buffer[m_length++] = key;
        m_buffer[m_length] = '\0';
        if (m_callback) {
            m_callback(m_buffer);
        }
    }
}

// CheckBox implementation
Wistar::CheckBox::CheckBox(CheckBoxinfo* checkbox) {
    m_info = *checkbox;
}

Wistar::CheckBox::~CheckBox() {
}

void Wistar::CheckBox::show() {
    uint32_t color = RGB(m_info.color.r, m_info.color.g, m_info.color.b);
    
    // Draw checkbox box
    struct gui_rect box;
    box.x = m_info.x;
    box.y = m_info.y;
    box.width = m_info.size;
    box.height = m_info.size;
    gui_draw_rect_outline(&box, color, 2);
    
    // Draw checkmark if checked
    if (m_info.checked) {
        gui_draw_line(m_info.x + 2, m_info.y + m_info.size / 2, 
                     m_info.x + m_info.size / 2, m_info.y + m_info.size - 2, color);
        gui_draw_line(m_info.x + m_info.size / 2, m_info.y + m_info.size - 2,
                     m_info.x + m_info.size - 2, m_info.y + 2, color);
    }
    
    // Draw label
    if (m_info.label) {
        uint32_t text_color = RGB(220, 220, 220);
        DrawString(g_gui_ctx.framebuffer, (char*)m_info.label, g_gui_ctx.pitch,
                   m_info.x + m_info.size + 8, m_info.y + 2, text_color);
    }
}

bool Wistar::CheckBox::isChecked() const {
    return m_info.checked;
}

void Wistar::CheckBox::setChecked(bool checked) {
    m_info.checked = checked;
}

void Wistar::CheckBox::toggle() {
    m_info.checked = !m_info.checked;
    if (m_callback) {
        m_callback(m_info.checked);
    }
}

void Wistar::CheckBox::setOnChanged(std::function<void(bool)> callback) {
    m_callback = callback;
}

void Wistar::CheckBox::handleMouseClick(int x, int y) {
    if (x >= m_info.x && x <= m_info.x + m_info.size &&
        y >= m_info.y && y <= m_info.y + m_info.size) {
        toggle();
    }
}

// Slider implementation
Wistar::Slider::Slider(Sliderinfo* slider) {
    m_info = *slider;
}

Wistar::Slider::~Slider() {
}

void Wistar::Slider::show() {
    uint32_t color = RGB(m_info.color.r, m_info.color.g, m_info.color.b);
    
    // Draw track
    struct gui_rect track;
    track.x = m_info.x;
    track.y = m_info.y + m_info.height / 2 - 2;
    track.width = m_info.width;
    track.height = 4;
    gui_draw_rect(&track, RGB(80, 80, 80));
    
    // Calculate handle position
    float ratio = (float)(m_info.currentValue - m_info.minValue) / (m_info.maxValue - m_info.minValue);
    int handle_x = m_info.x + (int)(ratio * (m_info.width - 20));
    
    // Draw handle
    struct gui_rect handle;
    handle.x = handle_x;
    handle.y = m_info.y;
    handle.width = 20;
    handle.height = m_info.height;
    gui_draw_rect(&handle, color);
    gui_draw_rect_outline(&handle, RGB(150, 150, 150), 1);
}

int Wistar::Slider::getValue() const {
    return m_info.currentValue;
}

void Wistar::Slider::setValue(int value) {
    if (value < m_info.minValue) value = m_info.minValue;
    if (value > m_info.maxValue) value = m_info.maxValue;
    m_info.currentValue = value;
}

void Wistar::Slider::setOnValueChanged(std::function<void(int)> callback) {
    m_callback = callback;
}

void Wistar::Slider::handleMouseDrag(int x, int y) {
    if (x >= m_info.x && x <= m_info.x + m_info.width) {
        float ratio = (float)(x - m_info.x) / m_info.width;
        int new_value = m_info.minValue + (int)(ratio * (m_info.maxValue - m_info.minValue));
        if (new_value != m_info.currentValue) {
            setValue(new_value);
            if (m_callback) {
                m_callback(m_info.currentValue);
            }
        }
    }
}

// ProgressBar implementation
Wistar::ProgressBar::ProgressBar(ProgressBarinfo* progress) {
    m_info = *progress;
}

Wistar::ProgressBar::~ProgressBar() {
}

void Wistar::ProgressBar::show() {
    uint32_t bg_color = RGB(m_info.bgColor.r, m_info.bgColor.g, m_info.bgColor.b);
    uint32_t fill_color = RGB(m_info.fillColor.r, m_info.fillColor.g, m_info.fillColor.b);
    
    // Draw background
    struct gui_rect bg;
    bg.x = m_info.x;
    bg.y = m_info.y;
    bg.width = m_info.width;
    bg.height = m_info.height;
    gui_draw_rect(&bg, bg_color);
    gui_draw_rect_outline(&bg, RGB(100, 100, 100), 1);
    
    // Draw fill
    float ratio = (float)m_info.value / m_info.maxValue;
    struct gui_rect fill;
    fill.x = m_info.x;
    fill.y = m_info.y;
    fill.width = (int)(ratio * m_info.width);
    fill.height = m_info.height;
    gui_draw_rect(&fill, fill_color);
}

int Wistar::ProgressBar::getValue() const {
    return m_info.value;
}

void Wistar::ProgressBar::setValue(int value) {
    if (value < 0) value = 0;
    if (value > m_info.maxValue) value = m_info.maxValue;
    m_info.value = value;
}

void Wistar::ProgressBar::setMaxValue(int max) {
    m_info.maxValue = max;
}

void Wistar::ProgressBar::increment(int amount) {
    setValue(m_info.value + amount);
}

// Timer implementation
Wistar::Timer::Timer() {
    m_startTime = 0;
    m_elapsedTime = 0;
    m_running = false;
    m_timeoutMs = 0;
    m_lastCheckTime = 0;
}

Wistar::Timer::~Timer() {
}

void Wistar::Timer::start() {
    if (!m_running) {
        m_startTime = Wistar::Time::GetMilliseconds();
        m_lastCheckTime = m_startTime;
        m_running = true;
    }
}

void Wistar::Timer::stop() {
    if (m_running) {
        m_elapsedTime += Wistar::Time::GetMilliseconds() - m_startTime;
        m_running = false;
    }
}

void Wistar::Timer::reset() {
    m_elapsedTime = 0;
    m_startTime = 0;
    m_lastCheckTime = 0;
    if (m_running) {
        m_startTime = Wistar::Time::GetMilliseconds();
        m_lastCheckTime = m_startTime;
    }
}

uint64_t Wistar::Timer::getElapsedMilliseconds() const {
    if (m_running) {
        return m_elapsedTime + (Wistar::Time::GetMilliseconds() - m_startTime);
    }
    return m_elapsedTime;
}

bool Wistar::Timer::isRunning() const {
    return m_running;
}

void Wistar::Timer::setOnTimeout(std::function<void()> callback, uint64_t milliseconds) {
    m_timeoutCallback = callback;
    m_timeoutMs = milliseconds;
}

void Wistar::Timer::update() {
    if (!m_running || !m_timeoutCallback || m_timeoutMs == 0) return;
    
    uint64_t currentTime = Wistar::Time::GetMilliseconds();
    uint64_t elapsedSinceLastCheck = currentTime - m_lastCheckTime;
    
    if (elapsedSinceLastCheck >= m_timeoutMs) {
        m_timeoutCallback();
        m_lastCheckTime = currentTime;
    }
}

} // namespace Wistar
