# Build ve QEMU

## Derleme

Çapraz derleyici: `x86_64-elf-gcc` (`/home/omerkerim/opt/cross/bin`). ISO üretimi:

```sh
make iso
```

Tam yeniden derleme için:

```sh
make -B iso
```

Çıktı: `WistarOS.iso`. 13 Aralık 2026’daki tam derleme başarılıydı. Derlemede USB ile ilgisiz, daha önceden var olan uyarılar görüldü (`kernel.c` kullanılmayan test görevleri, `e1000.c` pointer cast’leri gibi).

## QEMU USB denemesi

Denetleyici ve HID fareyi içeren test QEMU 10.2.2’de başarılı oldu. Dosya sistemi denemesi için proje dışındaki geçici bir 100 MiB disk kullanıldı. Test çıktısı `/home/omerkerim/Documents/Codex/2026-12-13/bak/work/wistaros-qemu-run-ht7oZu/debug.log` dosyasında.

Projede `make run` hedefi mevcut; yerel testte ISO, `qemu-xhci` ve `usb-mouse` kullanıldı. Dosya sistemi testi gerçek kullanıcı diskine yazmasın diye QEMU’ya geçici disk bağlandı.

## Temel değişikliklerden sonraki açılış

- RAM diskle headless açılış `/home/omerkerim/Documents/Codex/2026-12-13/bak/work/wistaros-smoke.y1rDa4/debug.log` dosyasına kaydedildi. WFS RAM disk formatı ve dört uygulamanın kurulumu loglandı.
- 64 MiB geçici AHCI diskiyle açılış `/home/omerkerim/Documents/Codex/2026-12-13/bak/work/wistaros-ahci.vJhm8i/debug.log` dosyasına kaydedildi. IDENTIFY sektör sayısı `0x20000`; boş diskte WFS olmadığı görülünce disk korunup sistem açıldı.
- Bu iki deneme etkileşimli File Manager/Notepad düzenleme akışını kapsamadı.

`make run` hedefi proje klasöründeki `disk.img` dosyasını kullanır. Güvenli tekrarlar için QEMU komutuna geçici disk yolu ver.

## User app UI denemeleri — 13 Aralık 2026

- `make iso` son değişikliklerle başarılı oldu.
- QEMU 10.2.2, 512 MiB RAM, `qemu-xhci` ve `usb-mouse` ile giriş ekranından masaüstüne geçildi.
- Notepad’i başlatma, `notes.txt` okuma, klavyeden `a` ekleme, fareyle Save, `write fd=3` ve ESC ile kernel’e dönüş doğrulandı. Kayıt: `/tmp/wistaros-inputcheck/debug.log`.
- File Manager’i masaüstündeki Files simgesinden başlatma, `/` listeleme, `new-1.txt` oluşturma, önizleme ve silme doğrulandı. Kayıt: `/tmp/wistaros-filescheck/debug.log`.
- Apps çalışırken `sys_poll_event` üzerinden xHCI transfer olayları işlendi. Bu deneme, önceki user-mode giriş `#GP` ve foreground app sırasında durmuş USB polling sorunlarını düzelttikten sonra yapıldı.
- Bu UI denemelerinde AHCI disk bağlanmadı; WFS RAM-backed idi. Güç kesilince içerik kalıcı olmaz. Kalıcı AHCI dosya sistemi/persistence ayrı test edilecek.

## Donanım testinden önce

QEMU’dan sonra gerçek bilgisayarda test et. PCI xHCI vendor/device kimliğini, USB aygıt türünü ve sonucu not et. QEMU’da geçen test fiziksel denetleyicilerle uyumluluğu tek başına kanıtlamaz.

## WGF / VirtIO GPU başlangıç kontrolü — 13 Aralık 2026

- `make clean` ardından `make iso` başarılı.
- QEMU 10.2.2, `-device virtio-vga`, xHCI ve USB mouse ile açılış kontrolü yapıldı. PCI scan `1AF4:1050` VirtIO GPU'yu gördü; sistem display backbuffer ve GUI başlangıcına kadar ilerledi. Debug log: `/tmp/wistaros-wgf-debug3.log`.
- Bu yalnızca PCI keşfi ve Limine framebuffer ile açılış kontrolüdür. VirtIO queue, resource veya GPU çizimi henüz test edilmedi.

## WGF / VirtIO-GPU 2D scanout — 13 Aralık 2026

- `make iso` başarılı oldu.
- QEMU 10.2.2 `virtio-vga`, xHCI ve USB mouse ile headless açılışta `scanout 0 is 1280x800`, `2D scanout backend active`, `VirtIO-GPU 2D scanout enabled` ve `GUI API initialized` görüldü.
- Control virtqueue üzerinden display info, resource/backing, scanout, transfer ve flush komutları başarıyla tamamlandı; log: `/tmp/wistaros-wgf-finalrun.log`.
- Bu kontrol komut yolunun çalıştığını doğrular; GUI görüntüsü gözle incelenmedi. CPU tarafı WGF rasterleştirmesiyle VirtIO-GPU 2D resource sunumu ayrıdır; 3D GPU hızlandırma yoktur.

## WGF damage / kısmi sunum güncellemesi — 13 Aralık 2026

- WGF ABI v2, damage alan callback'i, user `GUI_FLUSH` rect'i ve VirtIO-GPU bölgesel transfer/flush hattı eklendi.
- Kernel boşta her PIT tikinde tam ekranı göndermiyor; sahne değişince tam flip, imleç hareketinde eski/yeni imleç bölgeleri güncelleniyor.
- Son kaynaklarla `make iso` başarılı; `WistarOS.iso` güncellendi. Derlemede kernel içindeki kullanılmayan `test_task_a`/`test_task_b` fonksiyonları için uyarılar var.
- Bu son ISO QEMU'da çalıştırılmadı; yeni damage/present ve imleç akışının görsel doğrulaması bekliyor.

## Userspace WGF ve Notepad optimize build'i — 14 Aralık 2026

- `make iso` son userspace API ayrımı ve Notepad satır redraw değişiklikleriyle başarılı oldu. `userspace/libwgf.a`, Notepad ve File Manager ELF'leri yeniden üretildi.
- Kernel linkinden `graphics/gui.c` ve WGF renderer çıkarıldı; `kernel.elf` içinde WGF draw/present sembolleri yok. Kernel VirtIO-GPU driver ve `GUI_FLUSH` syscall damage ABI'si üzerinden sunum yapıyor.
- Bu build QEMU'da çalıştırılmadı; yeni uygulama arayüzü, Notepad yazma/Backspace/scroll ve mouse hareketi sonrası görünüm kullanıcı tarafından test edilmeyi bekliyor.

## Elle QEMU denemesi

`make run` proje içindeki `disk.img` dosyasını AHCI aygıtı olarak bağlar. WGF/GPU denemesi RAM-backed dosya sistemiyle de açılabildiği için kullanıcı diski bağlamadan başlat:

```sh
cd "/home/omerkerim/Documents/Codex/2026-10-20/referenced-chatgpt-conversation-this-is-an/work/WistarOS"
make iso
qemu-system-x86_64 \
  -cdrom WistarOS.iso \
  -m 512M \
  -device virtio-vga \
  -device qemu-xhci,id=xhci \
  -device usb-mouse,bus=xhci.0 \
  -debugcon file:/tmp/wistaros-wgf-test.log \
  -global isa-debugcon.iobase=0xe9 \
  -serial none -monitor none \
  -no-reboot -no-shutdown
```

Pencereyi kapattıktan sonra açılış kayıtlarını `grep -E "VirtIO-GPU|scanout|GUI API" /tmp/wistaros-wgf-test.log` ile kontrol edebilirsin. Bu komut sanal diski bağlamaz; RAM-backed dosyalar yeniden başlatmada kalıcı olmaz.

## Cursor/pitch ve duvar kâğıdı build'i — 14 Aralık 2026

- Son değişikliklerden sonra `make iso` başarılı; `WistarOS.iso` yenilendi.
- Derlemede `test_task_a` ve `test_task_b` için unused-function uyarıları göründü.
- Bu build QEMU'da başlatılmadı. Notepad imleç hareketi/iz temizliği ve masaüstü arka planı görsel kontrol bekliyor.
