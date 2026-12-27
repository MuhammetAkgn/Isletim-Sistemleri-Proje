# İşletim Sistemleri Dönem Projesi

Sakarya Üniversitesi, Bilgisayar Mühendisliği, 2026–2027 Güz

## Derleme ve çalıştırma

GCC, GNU Make ve POSIX iş parçacığı desteği gerekir. Linux veya MSYS2 UCRT64 ortamında proje kökünde çalıştırın.

```sh
make
./sistem config/ornek.txt
./sistem config/deney3.txt deney3-yeni.txt
```

Windows PowerShell'de MSYS2 UCRT64 araçları PATH üzerindeyse aşağıdaki komutlar kullanılabilir.

```powershell
mingw32-make
.\sistem.exe config/deney3.txt deney3-yeni.txt
```

İkinci argüman verilmezse olaylar ve özet terminale yazılır. Dosya adı verilirse olaylar dosyaya, özet ve kilitlenme uyarısı terminale yazılır. Dosyaya yazma mevcut içeriğin üzerine yazar. Teslim edilen günlükler `logs/` dizinindedir.

## Yapılandırma

`config/ornek.txt` yönergedeki örneği içerir. Boş satırlar, boşluklar ve `//` ile başlayan yorumlar kabul edilir. Satırların sırası serbesttir.

| Tanım | Anlamı |
|---|---|
| A[6] | A tamponunun kapasitesi 6 tamsayıdır. |
| t:60 | Toplam çalışma süresi 60 saniyedir. |
| P1>A | P1, A tamponuna üretir. |
| A>C1 | C1, A tamponundan tüketir. |
| A>C2>B | C2, A'dan aldığı değeri bir artırıp B'ye yazar. |
| P1:10 | P1, her üretim öncesi 10 ms bekler. |
| C1:10 | C1, her çıkarma sonrası 10 ms işlem süresi kullanır. |
| deadlock:1 | Karşılıklı aktarım yapan ilk iki tüketiciyle ilk aşamada bir kez kilitlenme deneyi çalıştırır. |

Tamponlar A–Z arasında tek harflidir. İşçi kimlikleri P veya C ve pozitif bir sayıdan oluşur. Her işçi için bir bağlantı ve bir süre gerekir. En az bir üretici ve bir tüketici olmak üzere toplam 3–128 işçi kabul edilir. Tampon kapasitesi 1–1.000.000, çalışma süresi 1–86.400 saniye, işçi süresi 1–60.000 ms olabilir. Aktarımda giriş ve çıkış farklı olmalıdır. Deney kipi için iki zıt yönlü aktarım gerekir.

## Deneyler

Her dosya 60 saniyelik tek bir çalıştırma tanımlar. Yeni ölçümleri ayrı dosyalara kaydetmek için proje kökünde şu komutu çalıştırın.

```sh
for i in 1 2 3 4 5
do
    ./sistem "config/deney$i.txt" "yeni-$i.txt" || exit 1
done
```

| Dosya | İş yükü |
|---|---|
| deney1.txt | 2 üretici, 2 tüketici, A[6] |
| deney2.txt | 10 üretici, 10 tüketici, A[20] |
| deney3.txt | 4 üretici, 5 tüketici, A[5] ve B[5]. C1 ve C2 ters sırada kilit ister. |
| deney4.txt | 4 üretici 50 ms, 10 tüketici 10 ms, A[5] |
| deney5.txt | 2 üretici 100 ms, 10 tüketici 10 ms, A[5] ve B[5]. İki A→B ve altı B→A aktarımı vardır. |

## Günlükleri okuma

Zaman damgaları başlangıca göre milisaniyedir. Her işçi için `ISCI` satırı sırasıyla üretilen, tüketilen, tamamlanan, koşul beklemesi sayısı, toplam bloke süre (ms) ve kilit çekişmesi sayısını verir.

Verim, tamamlanmış tüketici işlem sayısının gerçek geçen saniyeye bölümüdür. Bir aktarıcı işini çıkışa yazdığında tamamlar. Bir son tüketici işlem süresi bittiğinde tamamlar. Süre sınırında işlenmekte olan öğeler tüketim sayacında görünebilir. Ortalama bekleme, toplam bloke milisaniyenin koşul beklemesi sayısına bölümüdür. Yeniden uyandıktan sonra koşul hâlâ sağlanmıyorsa yeni bir bekleme sayılır. Planlanan üretim ve işleme uykuları bu ölçüme dahil değildir.

`TAMPON` satırlarından her kuyruk için eklenen − çıkan = kalan eşitliği kontrol edilebilir. Özetin `denge=OK` alanı kapasite, sahiplik ve sayaç denetimlerinin geçtiğini gösterir. Kilitlenme sayısı, izleyicinin saptadığı gerçek sahiplik döngülerini gösterir. Üçüncü deneyde ilk kilitler bırakılır ve normal işleme dönülür.

Kaynak dizininde `config.c` yapılandırmayı ayrıştırır, `producer.c` ve `consumer.c` işçi akışını yürütür. `sync.c` tampon sahipliğini, `monitor.c` bekleme grafiğini, `main.c` işçi yaşam döngüsünü ve istatistikleri yönetir. Teknik rapor `docs/REPORT.pdf` dosyasındadır.
