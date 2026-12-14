# WistarOS — proje notları

Bu klasör aynı zamanda WistarOS için Obsidian kasasıdır. Obsidian’da **Open folder as vault** seçip proje klasörünü aç. Projeyle ilgili kararları ve oturum özetlerini `notes/` içinde tutuyoruz.

## Şu anki durum

- Çekirdek C ve x86-64 assembly ile yazılıyor.
- `make -B iso` ile tam derleme ve ISO üretimi başarılı.
- QEMU’da Limine üzerinden açılış, xHCI denetleyicisinin başlatılması, HID USB farenin bulunması ve fare hareket raporlarının işlenmesi doğrulandı. User app açıkken xHCI olaylarını syscall üzerinden poll etme de denendi.
- Açılışta kalıcı diskin her seferinde biçimlendirilmesi kaldırıldı. WFS inode/bitmap sınırları, dosya okuma tampon kapasitesi, AHCI gerçek kapasite sorgusu ve task bekleme/context-switch mantığı düzeltildi.
- User app syscall katmanına GUI yazısı, dizin listeleme/silme ve mouse/key event desteği eklendi. File Manager ve Notepad ELF uygulamaları masaüstüne bağlandı.
- User-mode girişindeki GDT kod/veri selector sırası düzeltildi. App açıkken kernel ana döngüsü durduğu için xHCI input olaylarının kaçması da `poll_event` içinde sürücü polling’i ile çözüldü.
- Notepad ve File Manager fare/klavye, dosya oluşturma/önizleme/silme ve ESC ile çıkış akışları QEMU’da etkileşimli denendi. ACPI güç kapatma akışı QEMU’da doğrulandı.
- ISO `make iso` ile derlendi. QEMU kullanıcı arayüzü denemeleri RAM-backed dosya sistemi kullandı; bu denemelerde oluşturulan dosyalar sanal makine kapatılınca kalıcı olmaz.
- WGF C ABI v1; pitch/sınır kontrollü CPU yüzey çizimi, metin ve present callback içeriyor. Kernel GUI, Notepad ve File Manager kullanıyor. QEMU `virtio-vga` control queue ile VirtIO-GPU 2D scanout açılıyor; pikseller CPU'da rasterleştiriliyor, 3D hızlandırma yok.
- GPU keşfi salt okunur; PCI BAR boyutu ölçmek için aygıta geçici değer yazmıyor. Kernel SIMD/FPU durumunu henüz kurmadığı için kernel derlemesi SSE/MMX kullanmıyor.
- Gerçek bilgisayardaki USB donanımında henüz test yapılmadı.

## Notlar

- [[Roadmap]] — geliştirme sırası ve bulunan mantık sorunları
- [[WGF ve GPU]] — C API, GPU sürücüsü aşamaları ve QEMU sonucu
- [[USB xHCI]] — takıldığımız sorun, düzeltme ve QEMU kanıtı
- [[Build ve QEMU]] — derleme ve güvenli sanal makine denemesi
- [[Oturum günlüğü]] — tarihli ilerleme kaydı

## Çalışma biçimi

- Kaynak değişikliğini açıklayan kısa bir notu burada tut.
- Gerçek donanım sonucunu QEMU sonucundan ayrı kaydet.
- Bu klasör Git deposu değil. Eski `driver/usb.c`, `kernel.elf` ve `WistarOS.iso` yedekleri Codex çalışma alanındaki `work/wistaros-prechange/` klasöründe duruyor.
