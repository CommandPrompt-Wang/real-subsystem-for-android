// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 CommandPrompt-Wang

#include "h26xconfigmerger.h"

#include "scrcpyprotocol.h"

using namespace Scrcpy;
using namespace ScrcpyProtocol;

bool H26xConfigMerger::neededFor(quint32 codecId)
{
    // 与 demuxer.c:283-290 的判定完全一致：只有 H.26x 需要把 config 前置。
    // 其它 codec 的 config 包（若有）直接穿过去即可。
    return codecId == kCodecH264 || codecId == kCodecH265;
}

QByteArray H26xConfigMerger::merge(bool isConfig, QByteArray in)
{
    if (isConfig)
    {
        // 对应 packet_merger.c:25-36：记下负载，覆盖上一份（config 可能重发，
        // 例如编码器重建——只保留最新的，旧的对后续帧没意义）。
        // 注意**不是** append：两份 SPS/PPS 拼在一起不是合法码流。
        m_config = in;

        // 原样放行，让解码器自己忽略（decoder.c:47-51）。
        // 这样调用方不需要区分"这一包要不要送"，逻辑只有一条路。
        return in;
    }

    if (m_config.isEmpty())
    {
        // 绝大多数帧走这里：没有待前置内容，move 返回，零拷贝。
        return in;
    }

    // 对应 packet_merger.c:38-48：把 config 挪到包首，然后清空暂存。
    // 直接 prepend 到 in 上（而不是 config + in 新建一个），语义与 scrcpy 一致，
    // 也少一次临时对象。
    in.prepend(m_config);
    m_config.clear();
    return in;
}
