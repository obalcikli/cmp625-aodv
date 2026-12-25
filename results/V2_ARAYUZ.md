# V-AODV v2: ortak arayüz

Hazırlayan: Claude (Cowork), 25.12.2026. Dayanak: `MUTABAKAT.md`.

**Amaç:** Claude Code ve Cowork v2'yi ayrı ayrı yazıyor. `MUTABAKAT.md`'nin açık bıraktığı ve simülasyon
sonucunu değiştiren ayrıntılar burada sabitleniyor. Bunlar aynıysa iki kodun A, B, C ve V sonuçları
**birebir** aynı çıkmalı; çıkmazsa birinde hata var demektir.

Karşılaştırma bitene kadar iki taraf birbirinin kodunu okumasın.

## 1. Sonucu etkileyen kurallar (zorunlu)

1. **Gecikmenin yeri:** `RecvAodv` içinde, `AODVTYPE_RREQ` dalında, `RecvRequest` çağrısından önce.
   `UpdateRouteToNeighbor` gecikmesiz kalır. Karaliste ve duplicate kontrolü dahil `RecvRequest`'in
   tamamı gecikme sonunda çalışır.
2. **Hız okuma anı:** RREQ'nun alındığı an (gecikmenin başı).
3. **α=0:** `RecvRequest` doğrudan çağrılır, `Simulator::Schedule` kullanılmaz.
   **α>0:** Gecikme 0 çıksa bile `Simulator::Schedule` kullanılır.
4. **Gecikme hesabı** (en yakın mikrosaniyeye yuvarlanır; derleyici farkları sonucu bozmasın):
   ```cpp
   double ms = std::min(alpha * dV / vMax * unitMs, maxMs);   // dV: göreli hız vektörünün boyu
   Time delay = MicroSeconds(std::llround(ms * 1000.0));
   ```
5. **Yeniden yayın:** Yalnızca eski 0-10 ms jitter. v1'deki ek gecikme kaldırılır.
6. **C modunda düğüm seçimi:** Alınan **her** RREQ kopyası için bir çekiliş yapılır (duplicate'ler ve
   düğümün kendi RREQ'sunun geri gelen kopyaları dahil).
   - Akış: `UniformRandomVariable`, `Stream = 1000000 + düğüm ID`, öznitelik oluşturulurken verilir.
   - `k = GetInteger(0, N - 3)`; N = `NodeList::GetNNodes()`.
   - Kendisi ve gönderen dışındaki düğümler artan ID ile sıralanır, k'inci (0'dan başlayarak) seçilir.
   - V modunda ve α=0'da çekiliş yapılmaz.
7. **Kendine adresli paket düzeltmesi** v1'deki gibi korunur.
8. **İzleme etiketi ve sayaçlar** paket boyutunu, olay sırasını ve rastgele sayıları değiştirmez.

## 2. Parametreler

| Öznitelik (`ns3::aodv::RoutingProtocol`) | Senaryo seçeneği | Varsayılan |
|---|---|---|
| `VelocityAlpha`, `VelocityMax`, `VelocityDelayUnit`, `VelocityMaxDelay` | v1 ile aynı | v1 ile aynı |
| `VelocityRandomControl` | `--randomControl` | 0 |

## 3. CSV

Eski 27 sütun aynı ad ve sırayla kalır; yeniler sona eklenir. Karşılaştırmada kullanılacaklar:

| Sütun | Tanım |
|---|---|
| `randomControl` | 0 veya 1 |
| `avgHops` | `LocalDeliver`'da `64 - TTL + 1`, teslim edilen veri paketlerinin ortalaması |
| `rreqAttempts` | Kaynağın başlattığı RREQ sayısı (ring büyütme ve tekrarlar dahil) |
| `discoveries` | Rota aramaya yeni başlanan durum sayısı (aynı aramanın sonraki denemeleri hariç) |
| `lateRrep` | Kaynağa ulaşan ve o hedef için gönderilen son RREQ'dan daha eskisine ait RREP sayısı |
| `delayCount`, `delayMeanMs`, `delaySdMs` | Uygulanan gecikmeler (α>0 iken alınan her RREQ kopyası) |

Rota ömrü kayıtlarının biçimi serbest; bunlar özet değer düzeyinde karşılaştırılır.

## 4. Karşılaştırma (ana deneyden önce)

- Run 1-10, simTime 200, 10-30 m/s, vMax 30, maxDelay 50; 20/30/50 düğüm.
- A: GM. B, C (α=4) ve V (α=4): GM ve RWP. Toplam 210 koşu.
- A ve B: eski `standard`, `destonly` ve `rwp` α=0 sonuçlarıyla birebir aynı olmalı.
- C ve V: `txPackets`, `rxPackets`, `rreq`, `rrep`, `rerr`, `delayMs` iki kodda birebir aynı olmalı.
- Sonuçlar: Claude Code `results/v2_check_code/results.csv`, Cowork `results/v2_check_cowork/results.csv`.

Bir kural uygulanamıyorsa ya da yanlış görünüyorsa sessizce değiştirmeyin; bu dosyaya not düşün.
