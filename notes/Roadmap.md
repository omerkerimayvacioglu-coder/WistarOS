# WistarOS yol haritası

İşleri kullanıcının belirttiği sırayla götürüyoruz: önce temel OS mantığı, ardından uygulamalar ve sistem özellikleri.

## 1. Temeli güvenli ve tutarlı hale getir — sürüyor

- [x] xHCI HID fare transfer halkasının Cycle bit başlangıcını düzelt; QEMU’da fare raporlarını doğrula.
- [x] Açılışta kalıcı diski otomatik biçimlendiren akışı kaldır; geçerli dosya sistemini bağla ve bilinmeyen disk içeriğini koru.
- [x] WFS inode ve bitmap yerleşimini kapasiteyle tutarlı hale getir; eski WFS alanlarını ayrılmış inode/bitmap kapasitesiyle sınırla.
- [x] `wfs_read` için hedef tampon kapasitesi sınırı ekle.
- [x] Depolama aygıtının gerçek kapasitesini AHCI IDENTIFY ile öğren; LBA erişimini kapasiteyle sınırla.
- [x] `task_sleep` için PIT tick tabanlı bekleme uygula; context switch içinde RFLAGS sakla ve ölü task stack’ini çalışırken serbest bırakma.
- [ ] `wfs_write` ve dizin işlemlerinde blok ayırma/yazma kısmi hata dönüşlerini tutarlı geri al.
- [x] QEMU’da RAM disk açılışını ve geçici AHCI diskin kapasite/preserve akışını doğrula.
- [x] File Manager/Notepad arayüzlerini ve `task_sleep` tabanlı kısa app beklemesini QEMU’da dene.
- [ ] `task_sleep` zamanlamasını birden çok runnable task ile QEMU’da doğrula.

## 2. Orta katman ve dosya yöneticisi

- [x] Dosya/dizin, klavye-fare olayı ve GUI metni için user app syscall API’si oluştur.
- [x] `apps/file_manager.c` dosya/dizin gezme, metin önizleme, yeni dosya oluşturma ve boş dosya/dizin silme akışına dönüştürüldü.
- [x] Masaüstüne File Manager ve Notepad başlatma simgeleri eklendi.
- [x] QEMU’da kök dizini listele, dosya oluştur, metin önizle, sil ve ESC ile çık akışlarını dene.

## 3. Notepad

- [x] `apps/notepad.c` eklendi; `notes.txt` dosyasını orta katman API’siyle açıp kaydediyor.
- [x] Klavye ile sona yazma, backspace, satır sonu ve 16 KiB sınırı var; seçim/rasgele imleç taşıma sonraki iyileştirme.
- [x] QEMU’da Notepad’i aç, klavyeden yaz, fareyle Save’e bas ve ESC ile çık.

## 4. Temel sistem özellikleri

- [x] User app ESC ile `SYSCALL_EXIT` çağırıp kernel’e güvenli dönüyor; Notepad/File Manager çıkışı QEMU’da görüldü.
- [x] ACPI S5 güç kapatma syscall’ı ve masaüstü onayı eklendi; QEMU gerçekten kapandı.
- [x] Kapatma syscall’ı öncesi WFS senkronizasyonu ve storage flush ekle.
- [ ] Yeniden başlatma akışı ekle; gerçek donanım ve AHCI disk üzerinde açılış/persistence testi sonraki aşamada.

## 5. WGF grafik ve UI katmanı — sürüyor

- [x] `userspace/wgf/wgf.h` C ABI v3: XRGB8888 yüzey, clipped rect, kenar yumuşatmalı metin, vektör simgeleri, damage ve present callback'i.
- [x] WGF userspace C library'sini tek `userspace/libwgf.a` olarak derle; WistarOS app present/event adapter'ını ekle.
- [x] Notepad, File Manager, File Reader ve File Writer uygulamalarının tamamını ortak WGF C API'sine bağla.
- [x] Her foreground uygulama için ayrı, sayfa hizalı userspace çizim yüzeyi ayır; çıkışta eşlemeyi kaldırıp belleği serbest bırak.
- [x] Mouse damage/present işlemini ortak WGF app event API'sine taşı.
- [x] Kernel linkinden WGF renderer'ını ve eski widget GUI'sini çıkar; yalnızca damage rectangle ABI'sini ve cursor renderer'ını bırak.
- [x] Notepad'te satır index'i ve satır bazlı redraw kullan; mouse move olayında belgeyi tekrar çizme.
- [x] Uygulama yüzeyini ekran framebuffer'ından ayır; eski/yeni pointer alanını güncel temiz yüzeyden birleştirip tek GPU sunumu yap.
- [x] Kernel masaüstü simgelerini belirgin şekillere, cursor'ı yüksek kontrastlı ok biçimine yenile.
- [x] Adwaita Sans tabanlı kenar yumuşatmalı ortak yazı atlası ve WGF vektör simgeleri ekle.
- [x] Fare hareketi paket başına PS/2/xHCI seri loglarını hot path'ten kaldır.
- [x] VirtIO-GPU kaynak pitch'inde padding'e izin ver, GPU framebuffer tight stride'ını doğru kullan ve DMA size sınırlarını kontrol et.
- [x] Masaüstü için tek geçişli koyu gradient ve çapraz ışık bantlı duvar kâğıdı çiz.
- [x] WGF text rasterizer'ında pixel başına damage merge'i tek damage update'e indir.
- [x] VirtIO GPU PCI kimliğini (`1AF4:1050`) doğru eşleştir; PCI keşfinde BAR'ları değiştirme.
- [x] VirtIO PCI capability bölgelerini bul, feature pazarlığı ve control virtqueue kur.
- [x] VirtIO-GPU 2D resource/backing/scanout/transfer/flush ile WGF present backend'ini ekle.
- [x] QEMU 10.2.2 `virtio-vga` ile queue komutlarını, scanout kurulumunu ve WistarOS açılışını doğrula.
- [x] WGF damage rectangle'ını syscall ve VirtIO-GPU'ya kadar taşı; DMA kopyası, transfer ve flush alanını sınırla.
- [x] Boşta kernel UI döngüsünde tam ekran sunumunu durdur; fare hareketinde eski ve yeni imleç bölgelerini güncelle.
- [ ] Damage takibini tek bounding rectangle'dan çoklu rectangle listesine genişletmeyi değerlendir.
- [ ] Son WGF v2/kısmi sunum değişikliklerini QEMU'da gözle kontrol et ve uygulama present akışını tekrar doğrula.
- [x] Hedef sınır: GPU driver kernel'de; WGF kütüphanesi ve grafik uygulamaları userspace'te. Kernel ELF WGF rasterizer'ını linklemiyor.
- [ ] Birden çok eşzamanlı userspace surface için compositor ve pencere yaşam döngüsü modelini tasarla.
- [ ] C++ sarmalayıcıları; C ABI sabitlenince Rust `no_std` FFI katmanı.
- [ ] 3D hızlandırmayı ayrı virgl/3D protokolü işi olarak ele al; QEMU 2D yolu 3D rasterleştirmesini yazılımda yapar.

## Şu anki inceleme notları

- `kernel/kernel.c` artık her açılışta biçimlendirmiyor ve test dosyası yazmıyor. Geçerli WFS bağlanıyor; bozuk/boş kalıcı disk korunuyor. Yalnızca sıfırdan oluşturulan RAM disk otomatik hazırlanıyor.
- `struct wfs_inode` 320 bayt olduğundan yeni biçim inode başına bir blok ayırıyor. Eski biçimde `inode_blocks` 20 ise inode kullanımı 20 ile sınırlı; eski bitmap’in izleyebildiği blok sınırı da korunuyor.
- AHCI kapasitesi ATA IDENTIFY’ın LBA48 alanından alınıyor. 48-bit LBA desteklemeyen aygıt depolama backend’i olarak seçilmiyor.
- `wfs_read` tampon kapasitesini ve dosya için azami boyutu doğruluyor. `wfs_write` kısmi hata geri alımı hâlâ yapılacak.
- Task context switch artık RFLAGS saklıyor; görev dönerse hizalı dönüş trampoline’i `task_exit`’e götürüyor. Ölü task yalnızca başka task çalışırken temizleniyor.
- `apps/file_manager.c` root dahil dizin geziyor, metin önizliyor, yeni boş dosya oluşturuyor ve seçileni silebiliyor. QEMU’da `new-1.txt` oluşturma/önizleme/silme görüldü.
- `apps/notepad.c` root `notes.txt` dosyasını okuyor, klavyeden sona yazıyor, Backspace ve yeni satır kullanıyor, Save/ESC ile yazıyor. QEMU’da `a` yazımı ve `write fd=3` görüldü. İmleç taşıma/yerinde düzenleme sonraki iyileştirme.
- User-mode IRET geçişinde user code/data selector’ları ters kullanılıyordu (`#GP`, hata kodu `0x18`); GDT’deki düzene göre `CS=0x23`, `SS=0x1B` yapıldı.
- Foreground app çalışırken kernel UI loop’u durduğu için xHCI olayları poll edilmiyordu. `sys_poll_event` artık PS/2/xHCI girdilerini güncelliyor; app framebuffer flush cursor overlay çiziyor. Apps olay yokken 10 ms uyuyor.
- Son `make iso` başarılı. QEMU UI kontrolleri RAM-backed WFS üzerinde yapıldı; AHCI boş disk koruma ve kapasite sorgusu ayrı doğrulanmıştı. Fiziksel donanım/persistence ve çoklu task sleep testi açık.
- WGF/GPU aşaması: ABI v3 ve `userspace/libwgf.a` dört user app'te kullanılıyor; kernel WGF renderer'ını linklemiyor, sadece damage rectangle ABI'si ve kernel GPU driver kalıyor. VirtIO-GPU 2D scanout daha önce QEMU'da açıldı; en son ayrı app surface, cursor ve AA font değişiklikleri henüz QEMU'da görsel doğrulanmadı. Rasterleştirme CPU'da, 3D hızlandırma yok.

- WGF 3.0 güncellemesi: dört uygulama da aynı C library ve event adapter'ını kullanıyor. AA font ve ikonlar eklendi; app buffer artık ekran belleğine alias değil. Değişen alanlar kernel'de birleştirilip tek 2D present ile gönderiliyor. QEMU görsel kontrolü bekliyor.
- VirtIO-GPU init scanout ölçüsünü framebuffer ile karşılaştırıyor; framebuffer boyutu çarpım taşmasını ve GPU buffer'ının tight-pitch ile alias edilmesini reddediyor.

## Bitti sayma ölçütü

Bir katmanı tamamlandı saymak için kodda bulunması tek başına yeterli değil: sonraki uygulamanın gerçekten kullandığı, açılış/dosya verisini bozmayan, hata durumunu döndüren bir akış olmalı. Doğrulanmayan donanım davranışını notlarda açıkça ayrı tut.
