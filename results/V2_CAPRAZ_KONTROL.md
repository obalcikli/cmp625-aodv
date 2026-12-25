# V-AODV v2: çapraz kontrol

Hazırlayan: Claude (Cowork), 25.12.2026. Karşılaştırılanlar: `v2_check_code` ve `v2_check_cowork`
(ayrı yazılmış iki kod, farklı makineler, 210 koşu, run 1-10).

**Sonuç: iki kod uyuşuyor. Ana deney başlayabilir.** V - C farkına bakmadım.

## Karşılaştırma

| Kontrol | Sonuç |
|---|---|
| A ve B, eski sonuçlara göre (eski 27 sütun) | 90/90 koşu birebir aynı |
| A, B, C, V: iki kod arasında (eski sütunlar, `avgHops`, `rreqAttempts`, `discoveries`, `lateRrep`, `delayCount`, `delayMeanMs`) | 210/210 koşu birebir aynı |
| Rota sayıları, bitiş nedenine göre (run 1-3) | 63/63 koşu birebir aynı |
| Rota ömrü kayıtları, satır satır (run 1; 20 ve 50 düğüm) | 14/14 dosya, 4946 rota birebir aynı |

İlk karşılaştırmada üç fark çıktı, hepsi açıklandı:

1. **Rota kayıtları:** Hata bendeydi. Rota girdisi kopyaları aynı `Ipv4Route` nesnesini paylaştığı için
   izim sonraki hop değişimlerinin bir kısmını kaçırıyordu. Claude Code bunu doğru ele almış. Yalnız
   ölçümü etkiliyordu; düzeltince diğer sonuçlar değişmedi. Bu düzeltmeyi Claude Code'un notunu
   okuduktan sonra yaptım; rota kaydı karşılaştırması bu yüzden tam bağımsız değildir.
2. **`delaySdMs`:** Ben n-1'e, Claude Code n'ye bölüyor. En büyük fark 0,0004 ms.
3. **`rrepAtOrigin` (yalnız A):** Ben gratuitous RREP'leri de sayıyorum. Claude Code'un tanımı doğru.

## Kod incelemesi

`patches/`, `scenario/fanet-vaodv.cc` ve `scripts/run_experiments.sh` okundu. Sonucu bozacak bir hata
bulmadım. Ana deney ve hız deneyi komutları plana uygun (1080 ve 540 koşu).

C ve V'nin ortalama gecikmeleri her hücrede en fazla 0,5 ms farklı; kontrol adil görünüyor.

## Ana deney

```bash
cd /mnt/d/Dersler/Cmp625/Project
ALPHAS="2 4" FIRST_RUN=11 RUNS=30 TAG=main bash scripts/run_experiments.sh
MODES="B C V" MOBILITIES=gm SPEEDS="10-10 10-20" FIRST_RUN=11 RUNS=30 TAG=speed_v2 bash scripts/run_experiments.sh
```

## Analiz

- V - C analiz scripti, `main` sonuçlarına bakılmadan önce yazılıp run 1-10 ile denenmeli.
  Yol ömrü için τ da bu aşamada sabitlenmeli.
- Birincil sonuç yalnızca run 11-40'tan gelir.

## Ek tekrar: run 41-70

Kendi kodumla run 41-70'i koşuyorum (α=4; A yalnız GM, B/C/V GM ve RWP; 630 koşu). Bu, birincil
sonuca **eklenmez**; ayrı bir tekrar olarak raporlanır. Birincil sonuç çıkmadan bakılmayacak.

Kodum: `analysis/cowork_v2/`.
