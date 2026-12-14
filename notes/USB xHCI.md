# USB xHCI

## Kapsam

Mevcut sürücü `driver/usb.c`, xHCI denetleyicisini başlatıp HID fareyi buluyor. Bu aşamada hedef USB HID fare; genel USB aygıtları veya USB depolama desteği tamamlanmış sayılmaz.

## Durduran hata

Adresleme ve kontrol aktarımı başarılıydı. Fakat HID kesmeli giriş halkasına yazılan ilk Normal TRB’de Cycle bit `0` idi. `xhci_usb_mouse` sıfırlandığı için `interrupt_cycle` sıfır kalıyor; xHCI halkası ise Cycle bit `1` ile başlıyor. Güncel olmayan `WistarOS-usb.log` dosyasındaki `trb_control=00000424` değeri, TRB Cycle bitinin sıfır olduğunu; dequeue işaretçisinin başlangıç adresinde kaldığını gösteriyordu. Cycle bit eşleşmeyince denetleyici TRB’yi tüketmiyordu.

QEMU’nun xHCI uygulamasında da tüketici çevrim durumu ile TRB Cycle biti farklıysa halka okuyucusu TRB’yi hazır saymıyor: [QEMU xHCI ring fetch](https://github.com/qemu/qemu/blob/master/hw/usb/hcd-xhci.c#L3341-L3408).

## Düzeltme

`driver/usb.c` içindeki `xhci_address_port()` artık kontrol halkasıyla birlikte transfer halkası üretici çevrimini de `1` başlatıyor ve enqueue indislerini sıfırlıyor:

```c
dev->control_cycle = 1;
dev->control_enqueue = 0;
dev->interrupt_cycle = 1;
dev->interrupt_enqueue = 0;
```

## QEMU doğrulaması — 13 Aralık 2026

- QEMU 10.2.2, `qemu-xhci` ve `usb-mouse` ile açıldı.
- xHCI başlatıldı, USB aygıtı enumerate edildi ve HID fare endpoint’i DCI `03` olarak yapılandırıldı.
- İlk giriş TRB’si `trb_control=00000425` oldu; Cycle biti artık `1`.
- QEMU günlüğünde `transfer event DCI=03 code=01` ve ardından `usb mouse: dx=... dy=...` satırları görüldü. Fare hareketi çekirdek tarafından işlendi.
- File Manager/Notepad user app çalışırken de `sys_poll_event` üzerinden aynı xHCI transferleri işlendi; QEMU’da dosya oluşturma ve uygulama içi fare tıklaması doğrulandı.
- Deneme sırasında dosya sistemi için geçici bir sanal disk kullanıldı; proje içindeki `disk.img` bağlanmadı.

## Sonraki adım

Gerçek donanım testi henüz yapılmadı. Gerçek makinede denetleyici PCI kimliğini, USB hızını/portunu ve test edilen aygıtları kaydet. QEMU sonucunu fiziksel donanım desteği olarak sunma.
