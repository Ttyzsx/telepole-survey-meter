import 'dart:async';

import 'package:flutter/material.dart';

import '../models/live_series.dart';
import '../models/reading.dart';
import '../services/telepole_connection.dart';
import '../theme.dart';
import '../widgets/live_chart.dart';

/// กราฟสดเต็มจอ ดูได้ทันทีที่เชื่อมต่อ ไม่ต้องกดบันทึกก่อน
/// หมุนจอเป็นแนวนอนได้ กราฟจะกว้างขึ้นตาม
class LiveGraphScreen extends StatefulWidget {
  final TelepoleConnection connection;
  final Thresholds thresholds;
  final TrendMetric initialMetric;

  const LiveGraphScreen({
    super.key,
    required this.connection,
    required this.thresholds,
    this.initialMetric = TrendMetric.cpm,
  });

  @override
  State<LiveGraphScreen> createState() => _LiveGraphScreenState();
}

class _LiveGraphScreenState extends State<LiveGraphScreen> {
  /// ช่วงเวลาที่เลือกได้ (นาที) — const Map ใช้ Duration เป็น key ไม่ได้ จึงเก็บเป็นตัวเลข
  static const _windowMinutes = [1, 5, 15];

  Duration _window = const Duration(minutes: 5);
  late TrendMetric _metric = widget.initialMetric;

  /// อัปเดตข้อความ "ค่าล่าสุดเมื่อ x วินาทีที่แล้ว" แม้ยังไม่มีค่าใหม่เข้ามา
  Timer? _clock;

  @override
  void initState() {
    super.initState();
    _clock = Timer.periodic(
      const Duration(seconds: 1),
      (_) => setState(() {}),
    );
  }

  @override
  void dispose() {
    _clock?.cancel();
    super.dispose();
  }

  @override
  Widget build(BuildContext context) {
    return AnimatedBuilder(
      animation: widget.connection,
      builder: (context, _) {
        final connection = widget.connection;
        final history = connection.history;
        final hasCps = history.any((r) => r.cps != null);
        final metric = hasCps ? _metric : TrendMetric.cpm;
        final series = LiveSeries.from(
          history,
          now: DateTime.now(),
          window: _window,
          metric: metric,
        );
        final level = connection.latest == null
            ? HazardLevel.normal
            : widget.thresholds.levelFor(connection.doseRate);
        final color = AppTheme.colorFor(level);

        return Scaffold(
          appBar: AppBar(
            title: const Text('กราฟสด'),
            actions: [
              if (hasCps)
                Padding(
                  padding: const EdgeInsets.only(right: 12),
                  child: SegmentedButton<TrendMetric>(
                    showSelectedIcon: false,
                    segments: const [
                      ButtonSegment(value: TrendMetric.cpm, label: Text('CPM')),
                      ButtonSegment(value: TrendMetric.cps, label: Text('CPS')),
                    ],
                    selected: {metric},
                    onSelectionChanged: (s) =>
                        setState(() => _metric = s.first),
                  ),
                ),
            ],
          ),
          body: SafeArea(
            child: Padding(
              padding: const EdgeInsets.fromLTRB(12, 4, 12, 12),
              child: Column(
                crossAxisAlignment: CrossAxisAlignment.stretch,
                children: [
                  _Header(
                    latest: connection.latest,
                    metric: metric,
                    color: color,
                    linkState: connection.state,
                  ),
                  const SizedBox(height: 8),
                  _Stats(series: series),
                  const SizedBox(height: 8),
                  Expanded(
                    child: Container(
                      padding: const EdgeInsets.fromLTRB(4, 12, 8, 4),
                      decoration: BoxDecoration(
                        color: AppTheme.surface,
                        borderRadius: BorderRadius.circular(16),
                        border: Border.all(color: AppTheme.outline),
                      ),
                      child: LiveChart(
                        history: history,
                        window: _window,
                        metric: metric,
                        thresholds: widget.thresholds,
                        calibration: connection.calibration,
                        color: color,
                        labelSize: 12,
                      ),
                    ),
                  ),
                  const SizedBox(height: 10),
                  Wrap(
                    alignment: WrapAlignment.center,
                    spacing: 8,
                    children: [
                      for (final minutes in _windowMinutes)
                        ChoiceChip(
                          label: Text('$minutes นาที'),
                          selected: _window.inMinutes == minutes,
                          onSelected: (_) => setState(
                            () => _window = Duration(minutes: minutes),
                          ),
                        ),
                    ],
                  ),
                ],
              ),
            ),
          ),
        );
      },
    );
  }
}

class _Header extends StatelessWidget {
  final Reading? latest;
  final TrendMetric metric;
  final Color color;
  final LinkState linkState;

  const _Header({
    required this.latest,
    required this.metric,
    required this.color,
    required this.linkState,
  });

  @override
  Widget build(BuildContext context) {
    final r = latest;
    final value = r == null
        ? '--'
        : metric == TrendMetric.cps
            ? '${r.cps ?? '--'}'
            : r.cpm.toStringAsFixed(0);
    final unit = metric == TrendMetric.cps ? 'CPS' : 'CPM';

    final String status;
    if (linkState != LinkState.connected) {
      status = 'การเชื่อมต่อขาด';
    } else if (r == null) {
      status = 'รอค่าแรกจากหัววัด';
    } else {
      final ago = DateTime.now().difference(r.timestamp).inSeconds;
      status = 'ค่าล่าสุดเมื่อ $ago วินาทีที่แล้ว';
    }

    return Row(
      crossAxisAlignment: CrossAxisAlignment.end,
      children: [
        Text(
          value,
          style: TextStyle(
            fontSize: 44,
            fontWeight: FontWeight.w700,
            color: color,
            height: 1,
          ),
        ),
        const SizedBox(width: 6),
        Padding(
          padding: const EdgeInsets.only(bottom: 4),
          child: Text(unit, style: const TextStyle(color: AppTheme.textMuted)),
        ),
        const Spacer(),
        Padding(
          padding: const EdgeInsets.only(bottom: 4),
          child: Text(
            status,
            style: const TextStyle(color: AppTheme.textMuted, fontSize: 12),
          ),
        ),
      ],
    );
  }
}

/// ต่ำสุด / เฉลี่ย / สูงสุด ในช่วงเวลาที่กราฟแสดงอยู่
class _Stats extends StatelessWidget {
  final LiveSeries series;

  const _Stats({required this.series});

  @override
  Widget build(BuildContext context) {
    String fmt(double? v) => v == null ? '--' : v.toStringAsFixed(0);
    final interval = series.typicalInterval;
    return Row(
      children: [
        _chip('ต่ำสุด', fmt(series.min)),
        _chip('เฉลี่ย', fmt(series.mean)),
        _chip('สูงสุด', fmt(series.max)),
        _chip(
          'ส่งทุก',
          interval == null ? '--' : '${interval.toStringAsFixed(0)} s',
        ),
      ],
    );
  }

  Widget _chip(String label, String value) => Expanded(
        child: Column(
          children: [
            Text(
              label,
              style: const TextStyle(color: AppTheme.textMuted, fontSize: 11),
            ),
            Text(
              value,
              style: const TextStyle(fontSize: 16, fontWeight: FontWeight.w600),
            ),
          ],
        ),
      );
}
