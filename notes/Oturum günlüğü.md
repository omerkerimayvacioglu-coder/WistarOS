# Oturum günlüğü

## 13 Aralık 2026 — xHCI giriş halkası

- WistarOS klasörü bulundu. Proje C ve x86-64 assembly içeriyor; klasör Git deposu değil.
- USB fare transfer halkasında ilk TRB için Cycle bitinin sıfır kaldığı saptandı.
- `driver/usb.c` içinde `interrupt_cycle` başlangıç değeri `1` yapıldı.
- `make -B iso` başarılı oldu.
- QEMU’da xHCI/HID fare enumerasyonu, başarılı transfer olayları ve hareket raporlarının işlenmesi doğrulandı.
- QEMU dosya sistemi denemesi geçici diske yazdı. Gerçek donanım testi daha sonra yapılacak.

## 13 Aralık 2026 — temel mantık düzeltmeleri

- Çekirdek açılışındaki her-boot `wfs_format()` ve `test.txt` yazımı kaldırıldı. Geçerli dosya sistemi bağlanıyor; bilinmeyen kalıcı disk içeriğine yazılmıyor. İlk kullanımda yalnızca RAM disk biçimlendiriliyor.
- Uygulama ELF’leri zaten `Program` dizinindeyse yeniden inode oluşturulmuyor.
- WFS yeni biçiminde inode tablosu 32 ayrı inode bloğu ayırıyor. Eski 20 blokluk tabloya bağlanırken inode kapasitesi 20 ile sınırlandırılıyor. Bitmap erişimi ayrılmış bitmap blokları dışına çıkmıyor.
- `wfs_read()` hedef tampon kapasitesi alıyor ve dosya boyutunu bu kapasite ile doğrudan blok sınırına göre doğruluyor.
- AHCI depolama kapasitesi tahmini 1 milyon blok yerine IDENTIFY/LBA48 ile belirleniyor; tekli ve çoklu blok I/O sınırları kontrol ediliyor.
- `task_sleep()` PIT tick’lerini bekliyor. Task switch assembly’si RFLAGS saklıyor/geri yüklüyor; ölü task kendi stack’inde çalışırken serbest bırakılmıyor ve task dönüşü hizalı trampoline kullanıyor.
- User app syscall katmanına `GUI_TEXT`, `READDIR` ve `UNLINK` eklendi; path-based `open` da Program/Home alt klasörlerini destekliyor.
- `apps/file_manager.c` artık dizin geziyor, metin önizliyor, yeni boş dosya oluşturuyor ve seçileni silebiliyor. `apps/notepad.c` `notes.txt` için yazma, backspace ve kaydetme akışı sağlıyor. Notepad masaüstü kısayoluna eklendi.
- `make -B iso` başarılı.
- Headless QEMU RAM disk açılışı WFS’yi hazırladı ve `file_write.elf`, `file_read.elf`, `file_manager.elf`, `notepad.elf` kurulum kayıtlarını verdi; xHCI USB HID fare bulundu.
- Ayrı geçici 64 MiB AHCI diskte IDENTIFY `0x20000` sektör raporladı; boş diskte WFS magic bulunmayınca çekirdek diski biçimlendirmeden açılışa devam etti.
- Gerçek donanım ve user app arayüzleri o aşamada test edilmedi; app akışları aşağıdaki takip oturumunda QEMU’da sınandı.

## 13 Aralık 2026 — user mode, app girişleri ve xHCI olayları

- Notepad QEMU’da başlatılınca `iretq` üzerinde `#GP` verdi. Hata kodu `0x18`, GDT’de veri segmenti olan entry 3’ün kod selector’ı olarak kullanıldığını gösterdi. IRET frame’i GDT ile uyumlu hale getirildi: user `CS=0x23`, `SS=0x1B`.
- QEMU’da Notepad user mode’da açıldı; `notes.txt` okundu, klavyeden `a` eklendi, fareyle Save’e basınca `open`, `write`, `close` çağrıları görüldü ve ESC ile kernel’e dönüldü.
- App çalışırken kernel ana döngüsü xHCI poll edemiyordu. `sys_poll_event` PS/2 ve xHCI poll ediyor ve fare state değişimini user event’e iletiyor. User framebuffer flush sonrası cursor çiziliyor; File Manager ve Notepad mouse event’inde redraw ediyor.
- Masaüstüne Files simgesi eklendi; daha önce File Manager ELF’i WFS’ye kuruluyordu ama kullanıcı arayüzünden başlatılamıyordu.
- QEMU’da Files uygulaması root dizinini listeledi; fareyle `new-1.txt` oluşturuldu, önizleme açıldı ve silindi. ESC uygulamayı güvenle kapattı.
- Busy polling azaltmak için apps olay yokken `WISTAR_SYS_SLEEP(10)` kullanıyor. Bu sürüm File Manager açma/oluşturma akışından tekrar geçti.
- Bu UI testleri AHCI’siz RAM-backed WFS ile yapıldı; oluşturulan dosyalar QEMU kapandıktan sonra kalmaz. Fiziksel donanım ve AHCI persistence testi açık.
- Önceki QEMU denemesinde ACPI S5 güç kapatma onayı QEMU’yu gerçekten kapattı; log: `/home/omerkerim/Documents/Codex/2026-12-13/bak/work/wistaros-power-wwmqbira/debug.log`.

## 13 Aralık 2026 — WGF ve VirtIO-GPU 2D sunumu

- `graphics/wgf.h` / `graphics/wgf.c` ile C ABI v1 eklendi: XRGB8888 yüzey bağlama, pitch-aware clear, kırpılan pixel/rect ve present callback. Header, C++/Rust FFI için `extern "C"` içeriyor.
- `graphics/gui.c` temizleme/dikdörtgen yolları ve `kernel/kernel.c` masaüstü dikdörtgenleri WGF'ye taşındı. Eski `gui_clear()` pitch padding'ini gözetmiyordu; yeni satır bazlı çizim bunu düzeltti.
- PCI taramasına tam vendor/device eşleşme API'si eklendi. VirtIO GPU aygıtı `1AF4:1050` olarak tanımlanıyor; eski `1AF4:1040` eşlemesi kaldırıldı.
- VirtIO PCI capability bölgeleri okunuyor; BAR'lar boyutlandırmak için geçici yazılmıyor. VirtIO 1.0 feature pazarlığı ve polling control virtqueue eklendi; DMA queue ve framebuffer alanları 4 GiB altında.
- `GET_DISPLAY_INFO`, 2D resource/backing, `SET_SCANOUT`, transfer ve flush komutlarıyla QEMU 10.2.2 `virtio-vga` scanout başlatıldı. Kernel masaüstü ve user app present yolları WGF callback/flush hattına bağlı.
- Notepad ve File Manager C WGF API'siyle rect/metin çizip present ediyor. User framebuffer syscall ile kernel backbuffer'a kopyalanıyor ve oradan GPU scanout'a aktarılıyor.
- `make clean`, `make iso` başarılı. İlk QEMU denemesi struct sıfırlama sırasında SSE talimatında `#UD` verdi; kernel'de OSFXSR/SSE durumu kurulmadığı saptandı. Kernel derlemesine `-mno-mmx -mno-sse -mno-sse2` eklendi.
- QEMU 10.2.2'de `-device virtio-vga`, xHCI ve USB mouse ile WistarOS açıldı. PCI taraması `1AF4:1050` aygıtını buldu; WFS, display backbuffer ve GUI başlangıcına ulaşıldı. Log: `/tmp/wistaros-wgf-debug3.log`.
- `make iso` başarılı oldu. Headless QEMU açılışında `scanout 0 is 1280x800`, `2D scanout backend active`, `VirtIO-GPU 2D scanout enabled` ve `GUI API initialized` loglandı (`/tmp/wistaros-wgf-finalrun.log`). Bu, komut/scanout yolunu doğrular; görüntü gözle kontrolü ve fiziksel donanım testi açık.
- Bu henüz WGF GPU rasterleştirmesi değildir: piksel çizimi CPU'da, VirtIO-GPU 2D resource'u ekrana sunuyor. Dirty rect ve 3D/virgl sonraki işler; QEMU 2D backend'i 3D rasterleştirme sağlamaz.
- Mimari yön: GPU sürücüsü kernel driver olarak kalacak; WGF userspace framework olacak ve grafik uygulamaları userspace'te çalışacak. Mevcut WGF kernel bağlantısı geçiş aşamasında; sonraki UI geliştirmelerinde userspace/kernel arayüzü buna göre tasarlanacak.

## 13 Aralık 2026 — WGF damage ve kısmi sunum

- WGF C ABI v2'ye geçti. Çizim primitive'leri damage alanını otomatik işaretliyor; doğrudan piksel yazımı için açık damage API'si var. Değişiklik yoksa present callback çağrılmıyor.
- VirtIO-GPU sürücüsü yalnızca hasarlı rectangle'ın satırlarını DMA belleğine kopyalıyor ve aynı rect için `TRANSFER_TO_HOST_2D`/`RESOURCE_FLUSH` gönderiyor. Display backbuffer'ın bölgesel flip'i Limine framebuffer fallback'ini de destekliyor.
- User app `GUI_FLUSH` syscall'ı opsiyonel damage pointer alıyor; yüzey/rectangle sınırlarını doğrulayıp gerekli bölgeyi kernel backbuffer'a kopyalıyor. Notepad ve File Manager damage rect veriyor.
- Kernel ana döngüsünden her PIT tikindeki tam ekran sunumu kaldırıldı. Ekran sadece sahne değişince tam çevriliyor; fare hareketinde önce eski imleç alanı temiz backbuffer'dan geri alınıp sonra yeni alan sunuluyor.
- Kod gözden geçirmesi, sürekli tam yenileme kalkınca imlecin eski konumda iz bırakabileceğini ortaya çıkardı; bölgesel eski-imleç temizliği eklendi.
- Önceki temel VirtIO-GPU açılışı QEMU'da doğrulanmıştı. Son kodla `make iso` başarılı; bu ABI/partial-present değişikliklerinin görsel QEMU kontrolü bekliyor.

## 14 Aralık 2026 — WGF userspace library ve Notepad performansı

- Public WGF header/renderer `userspace/wgf/` altına taşındı. `userspace/libwgf.a` artık GUI app'lerinin ortak C kütüphanesi; `wgf_app` adapter'ı surface başlatma, syscall present, typed event ve sleep API'si veriyor.
- Kernel GPU driver `virtio_gpu_present_buffer()` ile buffer/pitch/damage alıyor. Syscall/driver tarafında paylaşılan tek WGF verisi `include/wgf_rect.h`; kernel WGF renderer ve legacy widget GUI'sini linklemiyor. Eski GUI kaynakları kernel build dışı.
- Bitmap fontu WGF ortak asset'i oldu. `graphics/pixel.c` yalnızca pixel/text helper fonksiyonlarını sağlıyor; font datası `userspace/wgf/font.c` içinde bir kere tanımlanıyor ve kernel + userspace build'leri ayrı object olarak bağlıyor.
- WGF `draw_text` dolu pikselleri doğrudan surface'e çizip rectangle damage'ı tek sefer hesaplıyor. Önceden her piksel `wgf_put_pixel()`/clip/merge yoluna giriyordu.
- Notepad, açılışta satır index'i oluşturuyor; karakter ekleme/Backspace sırasında cached visual-line bilgilerini güncelliyor ve değişen satırı redraw ediyor. Scroll olduğunda text pane yenileniyor. Fare hareketi artık document redraw/present çağırmıyor. File Manager'da da mouse motion için gereksiz redraw kaldırıldı.
- Notepad ve File Manager user ELF'leri sadece `userspace/libwgf.a` ile linkleniyor; eski pixel/string objeleri çıkarıldı.
- `make iso` başarılı. `kernel.elf` içinde WGF drawing/present sembolleri yok; Notepad ELF'inde WGF API sembolleri var. Bu oturumda QEMU açılmadı; yeni ISO'nun görsel QEMU kontrolü bekliyor.

## 14 Aralık 2026 — fare imleci ve masaüstü arka planı

- Notepad fare olaylarında belgeyi yeniden çizmeden imleç alanını damage olarak işaretleyip WGF present çağırıyor. Kernel eski imleç alanını userspace yüzeyinden geri yüklüyor, yenisini mevcut fare konumunda çiziyor; böylece uygulama açıkken imleç de hareket ediyor.
- PS/2 ve USB fare rapor yollarından her hareket paketinde seri konsola yazma kaldırıldı. Bu hot-path I/O, xHCI/IRQ işlemeyi ve fare yanıtını yavaşlatabiliyordu. Başlangıç ve tek seferlik hata tanıları tutuldu.
- `draw_desktop_wallpaper()` tek satır-sıralı framebuffer geçişinde koyu dikey gradient ve iki çapraz mavi/mor ışık bandı çiziyor; masaüstü görev çubuğuna ince vurgu çizgisi eklendi.
- VirtIO-GPU artık 32-bit piksel hizalı, en az `width * 4` olan kaynak pitch'ini kabul ediyor; pitch*height taşması ve 32-bit DMA backing uzunluğu taşması reddediliyor. GPU'nun kendi sıkı framebuffer stride'ı için kernel imleci ayrıca `width * 4` kullanıyor.
- `make iso` başarılı. Kernelde iki kullanılmayan test task fonksiyonu uyarısı sürüyor. QEMU açılışı yapılmadı; imleç hareketi/iz temizliği ve yeni duvar kâğıdının görsel kontrolü kullanıcı testinde.

## 14 Aralık 2026 — ortak WGF, cursor izi ve daha net arayüz

- File Reader ve File Writer da diğer iki grafik uygulamasıyla aynı `userspace/libwgf.a` kütüphanesine taşındı. Dört app'in build kuralı WGF'yi otomatik bağlıyor.
- `wgf_app_poll_event(app, event)` mouse damage/present işini ortaklaştırıyor; Notepad, File Manager, File Reader ve File Writer fare hareketinde aynı cursor davranışını alıyor.
- Kernel artık uygulamaya donanım framebuffer'ı alias etmiyor. `sys_exec` sayfa hizalı app yüzeyi ayırıyor, user mapping kuruyor ve uygulama dönünce mapping'i kaldırıp allocation'ı bırakıyor.
- `sys_gui_flush` önceki cursor alanı, yeni alan ve app damage'ını tek bölgeye birleştiriyor; temiz app surface'inden yeniden kopyalıyor ve tek present çağrısı yapıyor. Bu, önceki snapshot/restore yaklaşımından kaynaklanabilecek eski piksel izlerini engelliyor.
- WGF context API'si v3 oldu; ortak Adwaita Sans 12x18 coverage atlası alpha blending ile metni yumuşatıyor. Notepad/File Manager'a vektör simgeleri, masaüstüne anlamlı simge çizimleri ve ok biçimli yüksek kontrastlı cursor eklendi.
- `make iso` başarıyla tamamlandı. Bu turda QEMU açılmadı; görsel doğrulama hâlâ yapılmalı. VirtIO-GPU 2D yalnızca piksel aktarımı/sunumu yapıyor; primitive rasterleştirme CPU'da.
- VirtIO-GPU init scanout ve Limine framebuffer çözünürlüklerinin eşleşmesini doğruluyor; DMA framebuffer byte hesabı taşmaya karşı kontrol ediliyor ve kendi tight-pitch yüzeyinin padded pitch ile yanlış kullanımı reddediliyor.

## 14 Aralık 2026 — WGF uygulamalarının başlatılamaması

- Notepad ve benzeri masaüstü kısayolları tıklanınca açılmıyordu. WGF font/çizim kodu eklendikten sonra ELF'ler 34–40 KiB oldu; WFS dosyaları 32 doğrudan blokla 16 KiB ile sınırladığı için açılışta `Program` dizinine kurulmaları başarısız oluyordu.
- WFS v1 inode boyutu ve alan sırası korunarak, daha önce ayrılmış inode baytlarına bir dolaylı blok işaretçisi eklendi. Dosya üst sınırı 48 KiB oldu; okuma, yazma, küçültme ve silme yolları bu blokları yönetiyor.
- `sys_exec` ve dosya syscall tamponları yeni WFS üst sınırını kullanıyor. Yarım/stale uygulama inode'ları açılışta temizlenip yeniden kuruluyor; kurulum hataları seri logda görünür.
- `make iso` başarılı oldu. QEMU'da uygulama başlatma bu değişiklikten sonra ayrıca doğrulanmalı.
