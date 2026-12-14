# WGF ve GPU sürücüsü

## Karar

WGF (Wistar Graphics Framework) userspace kütüphanesi olacak; önce kararlı bir C ABI geliştirilecek. C++ katmanı bu ABI'yi sarmalayacak; Rust katmanı daha sonra `no_std` FFI ile bağlanacak. ABI değişiklikleri sürüm numarasıyla yapılacak. Grafik uygulamaları userspace süreçlerinde çalışacak.

GPU sürücüsü kernel driver olarak kalacak. Kernel sürücüsü aygıt erişimi, DMA ve VirtIO-GPU komut kuyruğunu yönetecek; WGF çizim API'si ve uygulama arayüzü userspace'te olacak. 14 Aralık 2026 güncellemesiyle kernel WGF renderer'ı ve eski widget GUI kernel linkinden çıkarıldı. Kernel damage rectangle ABI'sini, ekran sunum sürücüsünü, ortak salt-okunur font atlasını ve küçük cursor çizicisini kullanıyor. Eski `graphics/gui.c` kaynakları kernel build'inde yok.

## Çalışan ilk katman

- API: `userspace/wgf/wgf.h` v3, uygulama: `userspace/wgf/wgf.c`; ortak Adwaita Sans coverage atlası `userspace/wgf/font_coverage.inc`.
- Yüzey modeli: pixel pointer, genişlik, yükseklik, byte cinsinden pitch, XRGB8888 formatı.
- İşlemler: yüzey başlatma, clear, pixel, clipping yapan rect, kenar yumuşatmalı metin, vector icon ve present callback.
- Dört uygulama da public WGF C API'sini kullanıyor. Mouse damage/present ortak app adapter'ında.
- Uygulamaların ayrı sayfa hizalı userspace yüzeyi var; kernel ekrana yalnızca present sırasında birleştirilmiş damage kopyalıyor. Eşzamanlı pencere compositing'i henüz yok.
- `userspace/libwgf.a` build sırasında bir kez hazırlanıyor. `wgf_app.h` WistarOS surface init, dirty present ve typed event/sleep adapter'ını sağlıyor.
- `extern "C"` C ABI v3 var; C++/Rust sarmalayıcıları henüz yok.
- WGF context'i çizim primitive'lerinden değişen alanı otomatik bir bounding rectangle olarak biriktiriyor. Doğrudan `surface.pixels` yazan kod `wgf_context_damage()` çağırmalı. Temiz context için `wgf_present()` backend'i çağırmıyor; backend hatasında dirty alan korunuyor.
- Rasterleştirme CPU'da yapılıyor; VirtIO-GPU 2D komutları yalnızca transfer ve scanout sunumu yapıyor. Donanımda şekil/yazı çizimi için virgl/3D entegrasyonu gerekiyor.

## VirtIO-GPU 2D sunum yolu

- İlk aygıt QEMU VirtIO-GPU PCI (`1AF4:1050`). PCI keşfi aygıtı buluyor ve BAR'ları değiştirmiyor.
- `driver/gpu/virtio_gpu.c` PCI capability bölgelerini buluyor, VirtIO 1.0 özelliğini pazarlıyor ve polling control virtqueue kuruyor. İstek/tamamlama tamponları ile framebuffer DMA belleği 4 GiB altına ayrılıyor.
- Sürücü `GET_DISPLAY_INFO`, 2D resource/backing, `SET_SCANOUT`, `TRANSFER_TO_HOST_2D` ve `RESOURCE_FLUSH` komutlarını kullanıyor. `virtio_gpu_present_buffer()` damage satırlarını DMA framebuffer'a kopyalıyor; transfer ve flush da aynı alanla sınırlı. Masaüstünün bölgesel backbuffer flip'i hata durumunda Limine framebuffer kopyasına düşüyor.
- QEMU 10.2.2 `virtio-vga` ile `scanout 0` bilgisi alındı, resource ve scanout komutları başarıyla tamamlandı, logda `2D scanout backend active` ve `VirtIO-GPU 2D scanout enabled` görüldü. Headless açılış GUI API başlangıcına kadar ilerledi.
- Bu, WGF'nin GPU üzerinde rasterleştirildiğini göstermez: şekil ve metin pikselleri hâlâ CPU'da çizilir; GPU aygıtı 2D resource'u ekrana sunar. Fiziksel VirtIO aygıtları ve görüntünün gözle kontrolü henüz doğrulanmadı.

## Sıradaki işler

- Birden çok eşzamanlı app yüzeyi ve pencere compositor modelini tasarla. GPU DMA/MMIO erişimi kernel driver'da kalacak.
- Şimdiki damage takibi tek bounding rectangle biriktiriyor; dağınık küçük çizimlerde aradaki alan da gönderilebilir. Gerekirse dirty rectangle listesine geçir.
- Timeout, cihaz hatası, çözünürlük/pitch uyuşmazlığı ve fallback akışlarını daha kapsamlı ele al.
- WGF v2 ve kısmi sunum değişikliklerinden sonra QEMU'da ekranı görsel olarak ve Notepad/File Manager present akışını tekrar doğrula.
- Kernel SIMD/FPU başlangıcını güvenli biçimde kurduktan sonra derleme kısıtlarını yeniden değerlendir.
- C ABI oturunca C++ sarmalayıcısı, daha sonra `no_std` Rust FFI ekle.
- 3D hızlandırmayı ayrı virgl/3D protokolü işi olarak tasarla.

## Userspace WGF ve Notepad optimizasyonu — 14 Aralık 2026

- WGF public header/implementation `userspace/wgf/` altına alındı ve `userspace/libwgf.a` olarak uygulamalar için tek bir C API kütüphanesi üretildi. WistarOS app adapter'ı surface init, dirty present, typed input event ve sleep çağrılarını ortaklaştırıyor.
- `include/wgf_rect.h` syscall/driver için yalnızca rectangle veri biçimini paylaşıyor. GPU sürücüsü `virtio_gpu_present_buffer()` ile buffer/pitch/damage alıyor; kernel WGF renderer'ı, eski widget GUI'si veya framework fonksiyonlarını linklemiyor. Kernel ELF sembol kontrolünde WGF draw/present fonksiyonu bulunmadı; Notepad ELF'inde userspace WGF fonksiyonları bulundu.
- WGF text rasterizer'ı artık glyph piksellerini doğrudan yazıp damage'ı tek seferde kaydediyor; her piksel için tekrar validation/rectangle merge yapmıyor.
- Notepad görsel satır başlangıçları/uzunlukları için bir index tutuyor. Karakter ekleme ve silme sadece etkilenen satırı, viewport kayınca text pane'i yeniden çiziyor. Fare hareketi belge redraw yapmıyor; yalnızca imleç alanını damage edip kernel overlay'ini güncelliyor. File Manager da fare konum değişiminde full redraw yapmıyor.
- `make iso` başarılı; yeni userspace library ve uygulamalar ISO'ya gömüldü. Bu yeni mimari/Notepad akışı QEMU'da bu oturumda çalıştırılmadı; görsel doğrulama bekliyor.

## Damage/present iyileştirmesi — 13 Aralık 2026

- `graphics/wgf.h` ABI v2'ye geçti: present callback'i damage rectangle alıyor; WGF context'i değişiklikleri biriktiriyor ve temizken backend çağrısını atlıyor.
- `driver/gpu/virtio_gpu.c` ve `driver/display.c` yalnızca damage satırlarını DMA framebuffer'a kopyalayıp VirtIO-GPU transfer/flush komutlarını bölge için gönderiyor.
- `SYSCALL_GUI_FLUSH` üçüncü argümanla opsiyonel damage alıyor, user buffer ve rect sınırlarını doğruluyor, yalnızca gereken satırları kernel backbuffer'a kopyalıyor; Notepad ve File Manager bu akışı kullanıyor.
- Kernel ana döngüsü artık PIT tikinde boş yere tam ekran çevirmiyor. Sahne değişince tam ekran sunum; yalnızca fare hareketinde eski imleç alanını temizleme ve yeni 16x16 alanı sunma yapıyor.
- Cursora dair son gözden geçirmede, önceki tam ekran yenilemenin eski imleç izini tesadüfen sildiği görüldü. Hareket halinde eski imleç alanı temiz backbuffer'dan geri yükleniyor.
- En son kod değişikliğinden sonra `make iso` başarılı. QEMU görsel kontrolü bekliyor; kullanıcı yeni ISO'yu uyandıktan sonra deneyebilir.

VirtIO-GPU 2D yolu 3D hızlandırma değildir. QEMU'nun varsayılan 2D backend'inde 3D rasterleştirme yazılım renderer'ındadır. 3D komutları için virgl/GL backend'i ve WGF'nin üst seviye 3D API tasarımı gerekir.

## Kaynaklar

- [OASIS VirtIO 1.4: PCI kimlikleri ve GPU aygıtı](https://docs.oasis-open.org/virtio/virtio/v1.4/virtio-v1.4.pdf)
- [QEMU: VirtIO-GPU aygıtı ve 2D/virgl backend'leri](https://www.qemu.org/docs/master/system/devices/virtio/virtio-gpu.html)

## İmleç/pitch ve masaüstü duvar kâğıdı — 14 Aralık 2026

- Notepad pointer event'inde yalnızca pointer damage alanı ile present yapıyor; metin yüzeyi yeniden çizilmeden kernel eski imleç alanını temizleyip imleci yeni konumda sunabiliyor.
- Fare hareketi başına PS/2/xHCI seri debug yazımı kaldırıldı; paket başına seri I/O giriş hot path'ini geciktiriyordu.
- VirtIO-GPU source pitch doğrulaması `pitch >= width * 4` ve 4-byte hizalı olacak şekilde düzeltildi; boyut çarpımı ve 32-bit DMA backing uzunluğu kontrolleri eklendi. Kernel cursor overlay, GPU'nun sıkı `width * 4` stride'ını kullanıyor.
- Masaüstü arka planı koyu gradient ve çapraz mavi/mor ışık bantlarına yenilendi; üretimi tek framebuffer geçişinde.
- `make iso` başarılı; bu güncel imleç/duvar kâğıdı akışı QEMU'da gözle kontrol edilmedi. 2D VirtIO-GPU sunumu vardır; WGF rasterleştirmesi hâlâ CPU tarafındadır.

## Ortak WGF, iz temizliği ve görsel kalite — 14 Aralık 2026

- `apps/` altındaki File Reader ve File Writer artık Notepad ve File Manager ile aynı `userspace/libwgf.a`, event, yüzey ve present API'sini kullanan grafik uygulamaları.
- WGF app event adapter'ı fare hareketinde cursor alanını otomatik damage/present ediyor. Her GUI uygulamasının ayrı fare kodu yazması gerekmiyor.
- `sys_exec` her foreground uygulama için sayfa hizalı, ayrı çizim yüzeyi ayırıp user moduna eşliyor; çıkışta eşlemeyi kaldırıp allocation'ı serbest bırakıyor. Uygulama çizimi fiziksel scanout'a doğrudan yazılmıyor.
- İmleç compositor'ı eski/yeni pointer alanı ve app damage'ını tek bounding rectangle'a birleştiriyor. Kernel güncel, temiz app yüzeyinden tekrar kopyalayıp pointer çizer ve tek VirtIO-GPU present sunar; saklanmış eski arka plan pikseli kullanılmıyor.
- Adwaita Sans Regular'dan 12x18 grayscale coverage atlası üretildi; WGF ve kernel yazısı alpha blend ile kenar yumuşatıyor. Lisans `assets/fonts/ADWAITA-SANS-OFL.txt` altında.
- WGF vektör simgeleri Notepad ve File Manager kontrollerinde kullanılıyor; kernel masaüstü simgeleri anlamlı şekillere, pointer yüksek kontrastlı oka çevrildi.
- `make iso` başarılı oldu. Kod bu turda QEMU'da çalıştırılmadı; imleç izi, font yerleşimi ve yeni app yüzeylerinin görsel davranışı kullanıcı denemesinde doğrulanmalı.
- VirtIO-GPU 2D yolu hâlâ CPU'da rasterize edilmiş pikselleri sunuyor; gerçek donanım rasterleştirme için virgl/3D komut yolu sonraki mimari adım.
- GPU init scanout ölçüsünü Limine framebuffer ile eşleştiriyor; DMA boyut çarpımı taşması ve aynı GPU surface'inin padded pitch ile yorumlanması reddediliyor.
