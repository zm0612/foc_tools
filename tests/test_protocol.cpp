// test_protocol.cpp -- foc_link 协议编解码单元测试 (QtTest)
#include <QtTest/QtTest>
#include <vector>
#include <cstring>
#include "foc_link.h"

class TestProtocol : public QObject
{
    Q_OBJECT

private:
    // 把一段字节逐个喂给解析器，返回解析出的所有帧
    static std::vector<fl_frame_t> feed(const uint8_t *data, int n)
    {
        fl_parser_t p;
        fl_parser_init(&p);
        std::vector<fl_frame_t> frames;
        fl_frame_t f;
        for (int i = 0; i < n; ++i)
            if (fl_parser_push(&p, data[i], &f))
                frames.push_back(f);
        return frames;
    }

private slots:
    // --- CRC 已知向量: CRC-16/CCITT-FALSE("123456789") == 0x29B1 ---
    void crcKnownVector()
    {
        const char *s = "123456789";
        QCOMPARE(fl_crc16(reinterpret_cast<const uint8_t *>(s), 9),
                 quint16(0x29B1));
    }

    // --- 帧结构正确性: SOF/VER/TYPE/LEN/CRC 布局 ---
    void frameLayout()
    {
        uint8_t buf[FL_MAX_FRAME];
        int n = fl_encode_set_target(buf, sizeof(buf), 3.14f);
        QCOMPARE(n, 8 + 4);                 // 头6 + payload4 + crc2
        QCOMPARE(buf[0], uint8_t(FL_SOF0));
        QCOMPARE(buf[1], uint8_t(FL_SOF1));
        QCOMPARE(buf[2], uint8_t(FL_PROTO_VERSION));
        QCOMPARE(buf[3], uint8_t(FL_MSG_SET_TARGET));
        QCOMPARE(int(buf[4] | (buf[5] << 8)), 4);   // LEN
        quint16 crc = fl_crc16(&buf[2], 4 + 4);
        QCOMPARE(int(buf[10] | (buf[11] << 8)), int(crc));
    }

    // --- 遥测结构体完整往返 ---
    void telemetryRoundTrip()
    {
        fl_telemetry_t t;
        std::memset(&t, 0, sizeof(t));
        t.t_ms = 123456u; t.angle = 1.5f; t.angle_el = 2.1f;
        t.velocity = -42.25f; t.target = 100.0f;
        t.iq = 0.5f; t.id = -0.25f; t.uq = 6.0f; t.ud = 1.0f;
        t.v_bus = 24.0f; t.i_bus = 0.75f; t.temperature = 36.6f;
        t.mode = FL_MODE_VELOCITY;
        t.flags = FL_FLAG_ENABLED | FL_FLAG_OVERTEMP;

        uint8_t buf[FL_MAX_FRAME];
        int n = fl_encode_telemetry(buf, sizeof(buf), &t);
        QVERIFY(n > 0);

        auto frames = feed(buf, n);
        QCOMPARE(int(frames.size()), 1);
        QCOMPARE(frames[0].type, uint8_t(FL_MSG_TELEMETRY));

        fl_telemetry_t r;
        QCOMPARE(fl_decode_telemetry(&frames[0], &r), 0);
        QCOMPARE(r.t_ms, t.t_ms);
        QCOMPARE(r.angle, t.angle);
        QCOMPARE(r.angle_el, t.angle_el);
        QCOMPARE(r.velocity, t.velocity);
        QCOMPARE(r.iq, t.iq);
        QCOMPARE(r.id, t.id);
        QCOMPARE(r.v_bus, t.v_bus);
        QCOMPARE(r.temperature, t.temperature);
        QCOMPARE(r.mode, t.mode);
        QCOMPARE(r.flags, t.flags);
    }

    // --- 参数结构体往返 ---
    void paramsRoundTrip()
    {
        fl_params_t p;
        std::memset(&p, 0, sizeof(p));
        p.pole_pairs = 7; p.v_bus_nominal = 24.0f;
        p.velocity_limit = 200.0f; p.voltage_limit = 12.0f;
        p.mode = FL_MODE_POSITION;
        for (int i = 0; i < FL_LOOP_COUNT; ++i) {
            p.pid[i].kp = float(i + 1);
            p.pid[i].ki = float(i) * 0.1f;
            p.pid[i].kd = float(i) * 0.01f;
            p.pid[i].out_limit = 10.0f + i;
            p.pid[i].integ_limit = 5.0f + i;
        }
        uint8_t buf[FL_MAX_FRAME];
        int n = fl_encode_params(buf, sizeof(buf), &p);
        QVERIFY(n > 0);
        auto frames = feed(buf, n);
        QCOMPARE(int(frames.size()), 1);
        fl_params_t r;
        QCOMPARE(fl_decode_params(&frames[0], &r), 0);
        QCOMPARE(r.pole_pairs, p.pole_pairs);
        QCOMPARE(r.v_bus_nominal, p.v_bus_nominal);
        QCOMPARE(r.mode, p.mode);
        for (int i = 0; i < FL_LOOP_COUNT; ++i) {
            QCOMPARE(r.pid[i].kp, p.pid[i].kp);
            QCOMPARE(r.pid[i].ki, p.pid[i].ki);
            QCOMPARE(r.pid[i].out_limit, p.pid[i].out_limit);
        }
    }

    // --- 命令编解码往返 ---
    void commandsRoundTrip()
    {
        uint8_t buf[FL_MAX_FRAME];

        int n = fl_encode_set_mode(buf, sizeof(buf), FL_MODE_TORQUE);
        auto f = feed(buf, n);
        QCOMPARE(int(f.size()), 1);
        uint8_t mode = 255;
        QCOMPARE(fl_decode_set_mode(&f[0], &mode), 0);
        QCOMPARE(mode, uint8_t(FL_MODE_TORQUE));

        n = fl_encode_set_pid(buf, sizeof(buf), FL_LOOP_VELOCITY,
                              0.2f, 2.0f, 0.001f, 12.0f, 6.0f);
        f = feed(buf, n);
        QCOMPARE(int(f.size()), 1);
        uint8_t loop = 255; fl_pid_t pid;
        QCOMPARE(fl_decode_set_pid(&f[0], &loop, &pid), 0);
        QCOMPARE(loop, uint8_t(FL_LOOP_VELOCITY));
        QCOMPARE(pid.kp, 0.2f);
        QCOMPARE(pid.ki, 2.0f);
        QCOMPARE(pid.out_limit, 12.0f);

        n = fl_encode_ping(buf, sizeof(buf), 0xDEADBEEF);
        f = feed(buf, n);
        QCOMPARE(int(f.size()), 1);
        uint32_t tok = 0;
        QCOMPARE(fl_decode_u32(&f[0], &tok), 0);
        QCOMPARE(tok, uint32_t(0xDEADBEEF));

        n = fl_encode_stop(buf, sizeof(buf));
        f = feed(buf, n);
        QCOMPARE(int(f.size()), 1);
        QCOMPARE(f[0].type, uint8_t(FL_MSG_STOP));
        QCOMPARE(f[0].len, uint16_t(0));
    }

    // --- 粘包: 两帧连在一起应解析出两帧 ---
    void backToBackFrames()
    {
        uint8_t buf[FL_MAX_FRAME * 2];
        int n1 = fl_encode_stop(buf, sizeof(buf));
        int n2 = fl_encode_enable(buf + n1, sizeof(buf) - n1, 1);
        auto f = feed(buf, n1 + n2);
        QCOMPARE(int(f.size()), 2);
        QCOMPARE(f[0].type, uint8_t(FL_MSG_STOP));
        QCOMPARE(f[1].type, uint8_t(FL_MSG_ENABLE));
    }

    // --- 半包/逐字节: 分片不影响结果 (feed 本身就是逐字节, 这里验证跨缓冲) ---
    void fragmented()
    {
        uint8_t buf[FL_MAX_FRAME];
        int n = fl_encode_set_target(buf, sizeof(buf), -7.5f);
        fl_parser_t p; fl_parser_init(&p);
        fl_frame_t fr; int got = 0;
        // 一次喂半包，再喂另一半
        for (int i = 0; i < n; ++i) got += fl_parser_push(&p, buf[i], &fr);
        QCOMPARE(got, 1);
        float v = 0;
        QCOMPARE(fl_decode_set_target(&fr, &v), 0);
        QCOMPARE(v, -7.5f);
    }

    // --- 垃圾字节在前，应能重同步 ---
    void resyncAfterGarbage()
    {
        uint8_t frame[FL_MAX_FRAME];
        int n = fl_encode_enable(frame, sizeof(frame), 1);
        std::vector<uint8_t> stream = {0x00, 0xFF, 0xAA, 0x12, 0x55, 0x01};
        stream.insert(stream.end(), frame, frame + n);
        auto f = feed(stream.data(), int(stream.size()));
        QCOMPARE(int(f.size()), 1);
        QCOMPARE(f[0].type, uint8_t(FL_MSG_ENABLE));
    }

    // --- CRC 被破坏的帧应被丢弃, 且不影响后续正确帧 ---
    void crcRejectThenRecover()
    {
        uint8_t bad[FL_MAX_FRAME];
        int nb = fl_encode_set_target(bad, sizeof(bad), 1.0f);
        bad[7] ^= 0xFF;   // 破坏 payload 一个字节
        uint8_t good[FL_MAX_FRAME];
        int ng = fl_encode_set_target(good, sizeof(good), 2.0f);

        std::vector<uint8_t> stream(bad, bad + nb);
        stream.insert(stream.end(), good, good + ng);

        fl_parser_t p; fl_parser_init(&p);
        std::vector<fl_frame_t> frames; fl_frame_t fr;
        for (uint8_t b : stream)
            if (fl_parser_push(&p, b, &fr)) frames.push_back(fr);

        QCOMPARE(int(frames.size()), 1);     // 坏帧丢弃, 好帧保留
        QVERIFY(p.err_crc >= 1);
        float v = 0;
        QCOMPARE(fl_decode_set_target(&frames[0], &v), 0);
        QCOMPARE(v, 2.0f);
    }

    // --- 容量不足时编码应失败 ---
    void encodeCapacityGuard()
    {
        uint8_t small[4];
        QCOMPARE(fl_encode_stop(small, sizeof(small)), -1);
    }

    // --- 超长 LEN 字段应被丢弃而不崩溃 ---
    void oversizeLenRejected()
    {
        // 手工构造一个 LEN 超过上限的头
        std::vector<uint8_t> s = {FL_SOF0, FL_SOF1, FL_PROTO_VERSION,
                                  FL_MSG_TEXT, 0xFF, 0xFF /*LEN=65535*/};
        fl_parser_t p; fl_parser_init(&p);
        fl_frame_t fr;
        for (uint8_t b : s) fl_parser_push(&p, b, &fr);
        QVERIFY(p.err_len >= 1);
        // 之后仍能解析正常帧
        uint8_t good[FL_MAX_FRAME];
        int n = fl_encode_stop(good, sizeof(good));
        int got = 0;
        for (int i = 0; i < n; ++i) got += fl_parser_push(&p, good[i], &fr);
        QCOMPARE(got, 1);
    }
};

QTEST_MAIN(TestProtocol)
#include "test_protocol.moc"
