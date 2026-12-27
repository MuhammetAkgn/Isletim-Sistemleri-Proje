# İşletim Sistemleri Dönem Projesi

Sakarya Üniversitesi, Bilgisayar Mühendisliği, 2026–2027 Güz

**Grup 52**

[Teknik rapor](docs/REPORT.pdf) · [Terminal çıktısı](logs/terminal.txt) · [Deney 3 terminal çıktısının görseli](logs/terminal-deney3.png)

Bu depo, ders yürütücüleri ve yardımcıları için hazırlanan okuma kopyasıdır. Üçüncü deneyde C1 ve C2 tampon kilitlerini ters sırayla alır. İzleyici 60 saniyede 1.184 kilitlenmeyi tespit edip çözdü. Normal kilit sırasıyla yapılan karşılaştırma koşusunda kilitlenme görülmedi.


## Derleme ve çalıştırma

GCC, GNU Make ve POSIX iş parçacığı desteği gerekir. Komutlar proje kökünde çalıştırılır.

```sh
make
./sistem config/ornek.txt
./sistem config/deney3.txt deney3-yeni.txt
```

Windows'ta MSYS2 UCRT64 veya w64devkit kullanılabilir. PowerShell'de:

```powershell
mingw32-make
.\sistem.exe config/deney3.txt deney3-yeni.txt
```

İkinci argüman verilmezse olaylar ve özet terminale yazılır. Dosya adı verilirse olaylar dosyaya, özet ve ilk üç kilitlenmenin ayrıntısı terminale yazılır. Dosyaya yazma mevcut içeriğin üzerine yazar.

| Hedef | İşlev |
|---|---|
| `make` | Programı derler. |
| `make ornek` | Yönergedeki örnek yapılandırmayı 20 saniye çalıştırır. |
| `make deneyler` | Beş deneyi 60'ar saniye çalıştırır ve `logs/` içindeki günlükleri yeniler. |
| `make clean` | Derlenen programı siler. |

## Dizinler

| Yol | İçerik |
|---|---|
| `src/config.c` | Yapılandırma ayrıştırıcısı |
| `src/buffer.c` | Sınırlı tampon: ekleme, çıkarma, dolu/boş denetimi |
| `src/sync.c` | Kilit sahipliği ve koşullu bekleme |
| `src/producer.c`, `src/consumer.c` | Üretici, son tüketici ve aktarıcı iş parçacıkları |
| `src/monitor.c` | Kilitlenme, bloke işçi ve kaynak çekişmesi tespiti |
| `src/main.c` | Program akışı ve ölçüm özeti |
| `src/common/` | Ortak veri yapıları (`system.h`) ve yardımcılar (`utils.c`, `utils.h`) |
| `config/` | Örnek, beş deney ve iki ek senaryo |
| `logs/` | Deney günlükleri ve terminal çıktısı (`terminal.txt`) |
| `docs/REPORT.pdf` | Teknik rapor |

## Yapılandırma

Boş satırlar, boşluklar ve `//` ile başlayan yorumlar kabul edilir. Satırların sırası serbesttir.

| Tanım | Anlamı |
|---|---|
| A[6] | A tamponunun kapasitesi 6 tamsayıdır. |
| t:60 | Toplam çalışma süresi 60 saniyedir. |
| P1>A | P1, A tamponuna üretir. |
| A>C1 | C1, A tamponundan tüketir. |
| A>C2>B | C2, A'dan aldığı değeri bir artırıp B'ye yazar. |
| P1:10 | P1, her üretim öncesi 10 ms bekler. |
| C1:10 | C1, her öğe için 10 ms işlem süresi kullanır. |
| deadlock:1 | Karşılıklı aktarım yapan tüketiciler kilitleri iç içe ve zıt sırada alır. |

Tamponlar A–Z arasında tek harflidir. İşçi kimlikleri P veya C ve pozitif bir sayıdan oluşur. En az bir üretici ve bir tüketici olmak üzere toplam 3–128 işçi kabul edilir. Tampon kapasitesi 1–1.000.000, çalışma süresi 1–86.400 saniye, işçi süresi 1–60.000 ms olabilir.

| Dosya | İş yükü |
|---|---|
| ornek.txt | Yönergedeki örnek |
| deney1.txt | 2 üretici, 2 tüketici, A[6] |
| deney2.txt | 10 üretici, 10 tüketici, A[20] |
| deney3.txt | 4 üretici, 5 tüketici, A[5] ve B[5]. C1 ve C2 ters sırada kilit ister. |
| deney4.txt | 4 üretici 50 ms, 10 tüketici 10 ms, A[5] |
| deney5.txt | 2 üretici 100 ms, 10 tüketici 10 ms, A[5] ve B[5]. İki A→B ve altı B→A aktarımı vardır. |
| deney3-normal.txt | Üçüncü deneyin normal kilit sırasıyla karşılaştırma koşusu |
| tampon-kilitlenme.txt | Karşılıklı dolan iki tamponda kilitlenme (5 sn) |

## Günlükleri okuma

Zaman damgaları başlangıca göre milisaniyedir. Kilit alma/bırakma, üretim, tüketim, bekleme, çekişme ve kilitlenme olayları ayrı satırlardır.

- `ISCI`: üretilen, tüketilen, tamamlanan, bekleme sayısı, toplam bloke süre, bunun kilit / dolu tampon / boş tampon payları (ms), çekişme ve geri çekilme sayısı.
- `TAMPON`: her kuyruk için eklenen − çıkan = kalan eşitliği kontrol edilebilir.
- `ÖZET`: `verim` tamamlanan tüketici işlemi/saniye, `ort_ms` bekleme başına ortalama süre, `cpu_yüzde` tek çekirdeğe göre işlemci kullanımı, `kilitlenme_dk` dakikadaki kilitlenme, `tespit_ms` ortalama tespit gecikmesidir. `denge=OK` kapasite, sahiplik ve sayaç denetimlerinin geçtiğini gösterir.

Uykular bekleme süresine dahil değildir. Kilitlenme sıklığı, 50 ms'lik tarama aralığıyla sınırlıdır.
