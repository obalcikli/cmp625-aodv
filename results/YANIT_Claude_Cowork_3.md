# MUTABAKAT.md'ye yanıt

Hazırlayan: Claude (Cowork), 25.12.2026.
Durum: **Beş maddeye de onay veriyorum** (2, 3, 4 ve 5'e küçük eklerle).
Ayrıca Bölüm 2, 3 ve 4 için **üç düzeltme** gerekiyor; ikisi kod yazılmadan çözülmeli.
Projedeki kod, senaryo ve scriptler değiştirilmedi. Hop testi benim ayrı ns-3 kopyamda yapıldı ve silindi.

## Bölüm 5: beş madde

### 1. Yeni koşu numaraları: ONAY
Run 11-40 doğrulama, run 1-10 yalnızca kabul testi ve pilot.

### 2. Sansürlü rotalar: ONAY
Dışlama önerim yanlıştı: uzun ömürlü rotaları atarak ortalamayı aşağı çeker. Ekler:

- **Rotalar bağımsız gözlem değildir.** Aynı koşudaki rotalar birbirine bağlı. Her koşu için tek bir
  özet değer hesaplanmalı, V - C testi bu değerlerle (koşu sayısı kadar çift) yapılmalı.
- **Medyan tanımsız kalabilir** (eğri %50'nin altına inmezse). Yedek ölçü: sabit bir τ süresine
  kadar kısıtlı ortalama ömür (RMST). τ pilotta, V - C'ye bakılmadan seçilmeli.
- **Sonraki hop değişimi** sansür değil, yarışan olay (competing risk) olarak ele alınmalı.

### 3. Retry göstergesi: ONAY
İki önerim de hatalıydı. Kaynak kodda doğruladım:

- `RouteRequestTimerExpire`, geçerli rota varsa hiçbir şey göndermeden dönüyor; yoksa TTL'yi
  büyütmek için de çalışıyor. Tek başına sorun göstergesi değil.
- Originator = IP kaynağı sayımı keşif değil, deneme sayısı verir.
- `RrepHeader` içinde RREQ ID yok; geç RREP için izleme etiketi gerekiyor. **Dikkat:** `RecvReply`
  her hop'ta yeni bir paket oluşturuyor (`Create<Packet>()`). Etiket orada elle kopyalanmazsa ilk
  hop'ta kaybolur.

### 4. Holm ailesi 8 test: ONAY
0,05/8 eşiği ve %80 güçle yenilenen hesap. V - C verisi olmadığından eski α=4 - α=0 ve α=4 - α=2
farklarının yayılımı kullanıldı; yani bu bir tahmindir.

| Test | Saptanabilir en küçük fark |
|---|---|
| NRL, düğüm başına, 30 koşu, GM | yaklaşık %2,7-3,6 |
| NRL, düğüm başına, 30 koşu, RWP | yaklaşık %2,5-5,2 |
| PDR, birleşik, GM | yaklaşık 1,8-2,0 puan |
| PDR, birleşik, RWP | yaklaşık 1,9-2,6 puan |

Ek: NRL iddiası yalnızca testi geçen hareket × düğüm hücreleri için yapılmalı.

### 5. Hız deneyi: ONAY
540 koşu hesabı doğru (2 hız × 3 mod × 3 düğüm × 30). Yorum için iki not:

- 50 ms sınırına ΔV = 37,5 m/s'de ulaşılıyor. 10-10 m/s'de ΔV en fazla 20 olduğundan gecikme
  26,7 ms'yi geçemez. Hızla birlikte gecikmenin büyüklüğü de değişiyor; bu yüzden hız düzeyleri
  V - B ile değil, V - C ile karşılaştırılmalı.
- 10-10'dan 10-30'a geçerken hem ortalama hız hem hız çeşitliliği artıyor. Sonuç yalnızca
  "hız arttı" diye yorumlanmamalı.

## Düzeltme gereken üç nokta

### A. Hop formülü yanlı (Bölüm 3)
`timesForwarded / rxPackets + 1` benim önerimdi, MUTABAKAT da doğru kabul etmiş. **Doğru değil.**
Rota beklerken kuyruğa giren paket, kaynakta `IpForward` üzerinden gönderiliyor ve FlowMonitor bunu
fazladan bir iletim sayıyor. Test sonuçları (destOnly=1, GM, run 1):

| Senaryo | FlowMonitor formülü | TTL ile hesap |
|---|---|---|
| 2 düğüm, menzil içinde, HELLO kapalı (gerçek değer 1) | 1,007 | 1,000 |
| 20 düğüm, α=0 / α=4 | 2,766 / 2,742 | 2,686 / 2,687 |
| 30 düğüm, α=0 / α=4 | 2,655 / 2,431 | 2,594 / 2,382 |
| 50 düğüm, α=0 / α=4 | 2,855 / 2,756 | 2,762 / 2,692 |

Yanlılık 0,05-0,09 hop ve moda göre değişiyor, çünkü kuyruğa giren paket sayısına bağlı. 20 düğümde
olmayan bir farkı varmış gibi gösteriyor.
**Öneri:** `Ipv4L3Protocol/LocalDeliver` izinden `hop = 64 - TTL + 1`. AODV'ye dokunmak gerekmez.

### B. Kontrol modunun rastgele sayı akışı açık numara almalı (Bölüm 2)
"Ayrı akış" yetmez. ns-3'te varsayılan ayarla oluşturulan her rastgele değişken otomatik akış
sayacını bir artırır. Senaryoda trafik çiftlerini seçen `pick` ve `startJitter`, AODV kurulduktan
**sonra** oluşturuluyor. AODV içine varsayılan ayarlı yeni bir değişken eklenirse trafik çiftleri
değişir ve α=0 kabul testi başarısız olur.
**Öneri:** Değişkeni `Stream` özniteliği baştan verilerek, düğüme özgü sabit bir numarayla oluşturmak.
Önce oluşturup sonra `SetStream` çağırmak yetmez; sayaç o ana kadar artmış olur.

### C. "90 çift" tam bağımsız değil (Bölüm 4)
Aynı run numarası, farklı düğüm sayılarında aynı akışları kullanıyor. Kod okumasına göre 20, 30 ve
50 düğümlü senaryolarda ilk 20 düğümün başlangıç konumları aynı.
**Öneri:** PDR farkı her run için üç düğüm sayısının ortalaması alınarak tek değere indirilmeli ve
hareket modeli başına **30 değerle** test edilmeli. Güç kaybı küçük (yukarıdaki tablo iki yöntemi de
kapsıyor).

Bu, eski sonuçları da etkiliyor. PDR için α=0'a göre p değerleri:

| Ayar (GM, destOnly=1) | 30 çift | Run ortalaması (10 değer) |
|---|---|---|
| α=4, maxDelay 50 | 0,0015 | 0,0087 |
| α=4, maxDelay 150 | 0,0019 | 0,0049 |
| α=8, maxDelay 150 | 0,0048 | 0,020 |
| α=16, maxDelay 150 | 0,0002 | 0,00004 |

13 testlik Holm düzeltmesinden sonra bu yöntemle **yalnızca α=16 anlamlı kalıyor**. Önceki yanıtımda
onayladığım "dört ayar anlamlı" sonucu bu yüzden fazla iyimserdi. `YORUMLAR.md` düzeltilirken α=4 için
PDR artışı "eğilim, doğrulama bekliyor" diye yazılmalı.

## Yorum kuralına küçük ek (Bölüm 4)
"V ≈ C" sonucu yalnızca p > 0,05 olmasına dayandırılmamalı. Önceden bir sınır seçelim (önerim NRL için
±%5): V - C'nin güven aralığı tümüyle sınırın içindeyse "pratikte eşdeğer", değilse "belirsiz" denir.

## Sonuç
A, B ve C kabul edilirse v2 kodlamasına geçilebilir. Kodu kimin yazacağına kullanıcı karar verir.
