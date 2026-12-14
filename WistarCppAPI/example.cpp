//
// WistarOS C++ API Etkileşimli Örnek
// Bu dosya, Wistar C++ API'nin etkileşimli özelliklerini gösterir
//

#include "UI.hpp"
#include "os.hpp"
#include "../include/gui.h"

// Global değişkenler
int clickCount = 0;
bool checkBoxState = false;
int sliderValue = 50;
int progressValue = 0;

// Callback fonksiyonları
void onButtonClick() {
    clickCount++;
    // Butona tıklandığında çalışacak kod
}

void onCheckBoxChanged(bool checked) {
    checkBoxState = checked;
}

void onSliderChanged(int value) {
    sliderValue = value;
}

void onTextChanged(const char* text) {
    // Metin değiştiğinde çalışacak kod
}

void onTimerTick() {
    // Timer her tetiklendiğinde çalışacak kod
    progressValue++;
    if (progressValue > 100) progressValue = 0;
}

int main() {
    // GUI'yi başlat (framebuffer, pitch, width, height)
    // Bu değerler kernel'den alınmalı
    // gui_init(framebuffer, pitch, width, height);
    
    // Window oluşturma (sürüklenebilir)
    Wistar::Windowinfo windowInfo;
    windowInfo.width = 900;
    windowInfo.height = 700;
    windowInfo.title = "WistarOS Etkileşimli Demo";
    windowInfo.color = {30, 30, 40};
    windowInfo.x = 50;
    windowInfo.y = 50;
    windowInfo.bpp = 32;
    
    Wistar::Window window(&windowInfo);
    window.setDraggable(true);
    window.show();
    
    // Label oluşturma
    Wistar::Text labelText;
    labelText.width = 300;
    labelText.height = 20;
    labelText.text = "WistarOS C++ Etkileşimli API";
    labelText.x = 300;
    labelText.y = 80;
    
    Wistar::Label label(&labelText);
    label.show();
    
    // Button oluşturma (std::function callback ile)
    Wistar::Buttoninfo buttonInfo;
    buttonInfo.width = 150;
    buttonInfo.height = 40;
    buttonInfo.text = "Tıkla";
    buttonInfo.x = 100;
    buttonInfo.y = 150;
    buttonInfo.color = Wistar::Color::Blue();
    
    Wistar::Button button(&buttonInfo);
    button.setOnClick([]() {
        clickCount++;
        // Lambda ile callback
    });
    button.show();
    
    // TextBox oluşturma (metin girişi)
    Wistar::TextBoxinfo textboxInfo;
    textboxInfo.width = 200;
    textboxInfo.height = 30;
    textboxInfo.placeholder = "Metin girin...";
    textboxInfo.x = 100;
    textboxInfo.y = 220;
    textboxInfo.bgColor = Wistar::Color::RGB(50, 50, 60);
    textboxInfo.textColor = Wistar::Color::White();
    textboxInfo.maxLength = 50;
    
    Wistar::TextBox textbox(&textboxInfo);
    textbox.setOnTextChanged(onTextChanged);
    textbox.show();
    
    // CheckBox oluşturma
    Wistar::CheckBoxinfo checkboxInfo;
    checkboxInfo.size = 20;
    checkboxInfo.label = "Seçenek";
    checkboxInfo.x = 100;
    checkboxInfo.y = 280;
    checkboxInfo.checked = false;
    checkboxInfo.color = Wistar::Color::Green();
    
    Wistar::CheckBox checkbox(&checkboxInfo);
    checkbox.setOnChanged(onCheckBoxChanged);
    checkbox.show();
    
    // Slider oluşturma
    Wistar::Sliderinfo sliderInfo;
    sliderInfo.width = 200;
    sliderInfo.height = 20;
    sliderInfo.x = 100;
    sliderInfo.y = 340;
    sliderInfo.minValue = 0;
    sliderInfo.maxValue = 100;
    sliderInfo.currentValue = 50;
    sliderInfo.color = Wistar::Color::Cyan();
    
    Wistar::Slider slider(&sliderInfo);
    slider.setOnValueChanged(onSliderChanged);
    slider.show();
    
    // ProgressBar oluşturma
    Wistar::ProgressBarinfo progressInfo;
    progressInfo.width = 200;
    progressInfo.height = 20;
    progressInfo.x = 100;
    progressInfo.y = 400;
    progressInfo.value = 0;
    progressInfo.maxValue = 100;
    progressInfo.fillColor = Wistar::Color::Yellow();
    progressInfo.bgColor = Wistar::Color::RGB(60, 60, 60);
    
    Wistar::ProgressBar progress(&progressInfo);
    progress.show();
    
    // Timer oluşturma (animasyon için)
    Wistar::Timer timer;
    timer.setOnTimeout(onTimerTick, 100); // Her 100ms'de bir
    timer.start();
    
    // 2D Nesneler - Üçgen (renkli)
    Wistar::Triangle triangle;
    triangle.p1 = {500, 150};
    triangle.p2 = {450, 250};
    triangle.p3 = {550, 250};
    triangle.color = Wistar::Color::Red();
    
    Wistar::Object::Triangle2d triangle2d(&triangle);
    triangle2d.show();
    
    // 2D Nesneler - Daire (renkli)
    Wistar::Circleinfo circle;
    circle.center = {500, 350};
    circle.radius = 50;
    circle.color = Wistar::Color::Magenta();
    
    Wistar::Object::Circle2d circle2d(&circle);
    circle2d.show();
    
    // 2D Nesneler - Dikdörtgen (renkli)
    Wistar::Rectangle rect;
    rect.x = 450;
    rect.y = 450;
    rect.width = 150;
    rect.height = 100;
    rect.color = Wistar::Color::RGB(100, 150, 200);
    
    Wistar::Object::Rectangle2d rect2d(&rect);
    rect2d.show();
    
    // Event handling
    Wistar::Event::MouseEvent mouseEvent;
    Wistar::Event::KeyboardEvent keyboardEvent;
    
    // Main loop
    while (1) {
        // Timer güncelle
        timer.update();
        
        // ProgressBar güncelle
        progress.setValue(progressValue);
        
        // Event polling
        Wistar::Event event;
        if (Wistar::GUI::PollEvent(event)) {
            if (event.type == Wistar::Event::Type::Mouse) {
                // Window sürükleme
                window.handleMousePress(event.mouse_x, event.mouse_y);
                window.handleMouseDrag(event.mouse_x, event.mouse_y);
                
                // Slider sürükleme
                slider.handleMouseDrag(event.mouse_x, event.mouse_y);
                
                // CheckBox tıklama
                checkbox.handleMouseClick(event.mouse_x, event.mouse_y);
                
                if (event.mouse_buttons & 0x01) {
                    // Sol tık
                }
                if (event.mouse_buttons & 0x02) {
                    // Sağ tık
                }
            } else if (event.type == Wistar::Event::Type::Key) {
                // TextBox'a karakter gönder
                textbox.handleKey(event.key_char);
            }
        }
        
        // GUI çizim
        window.show();
        button.show();
        textbox.show();
        checkbox.show();
        slider.show();
        progress.show();
        triangle2d.show();
        circle2d.show();
        rect2d.show();
        
        // GUI present
        // gui_present();
        
        // CPU'yu biraz rahatlat
        Wistar::Process::Yield();
    }
    
    return 0;
}
