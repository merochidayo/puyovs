#include "AI.h"
#include "player.h"
#include <algorithm>
#include <cmath>

namespace ppvs{
AI::AI(player* pl)
{
    m_player = pl;
    bestPos = 0;
    bestRot = 0;
    bestChain = 0;
    timer = 0;
    pinch = false;
    m_level = 10; // デフォルト最高レベル（UI連携前は10で動作）
}

AI::~AI()
{
}

void AI::setLevel(int lvl)
{
    if (lvl < 1) lvl = 1;
    if (lvl > 10) lvl = 10;
    m_level = lvl;
}

void AI::prepare(movePuyoType mpt, int color1, int color2)
{
    m_type = mpt;
    m_color1 = color1;
    m_color2 = color2;
    m_bigColor = color1;
    timer = 0;
    m_player->controls.Down = 0;
}

void AI::findLargest()
{
    fieldProp prop = m_player->activeField->getProperties();
    int bestScore = -999999;
    int maxChainFound = 0;

    bestPos = 0;
    bestRot = 0;

    // レベル1は完全ランダムに近い挙動
    if (m_level == 1 && getRandom(100) < 75)
    {
        bestPos = getRandom(prop.gridX);
        bestRot = getRandom(4);
        bestChain = 0;
        return;
    }

    // 現在のフィールドの各列の高さを取得
    int colHeights[16] = {0};
    for (int x = 0; x < prop.gridX && x < 16; x++)
    {
        int h = 0;
        for (int y = 0; y < prop.gridY; y++)
        {
            if (!m_player->activeField->isEmpty(x, y))
                h = y + 1;
        }
        colHeights[x] = h;
    }

    // ピンチ判定（2列目または3列目が高い場合）
    bool isDanger = pinch || (colHeights[2] >= prop.gridY - 4) || (colHeights[3] >= prop.gridY - 4);

    // 全列・全回転をシミュレーション
    for (int i = 0; i < prop.gridX; i++)
    {
        m_pos[0].x = i;
        m_pos[0].y = prop.gridY;

        for (int j = 0; j < 4; j++)
        {
            if (m_type != BIG)
                m_rotation = j;
            else
                m_color1 = j;

            setRotation();

            // 壁はみ出しチェック
            bool outOfBounds = false;
            for (int k = 0; k < 4; k++)
            {
                if (m_pos[k].x < 0 || m_pos[k].x >= prop.gridX)
                {
                    outOfBounds = true;
                    break;
                }
            }
            if (outOfBounds) continue;

            int chain = predictChain();
            int score = evaluatePlacement(i, j);

            // レベルに応じた発火判断（目標連鎖数）
            int targetChain = 2 + (m_level - 1); // Lv2:3連鎖 〜 Lv10:11連鎖
            if (isDanger) targetChain = 2;       // ピンチ時は2連鎖以上ですぐ発火

            if (chain >= targetChain)
            {
                // 目標連鎖に達した、またはピンチなら高得点で発火
                score += chain * 5000;
            }
            else if (chain > 0)
            {
                // 目標未満の暴発（単発〜小連鎖）は高レベルほど強く避ける
                if (m_level >= 5 && !isDanger)
                    score -= (targetChain - chain) * (m_level * 120);
                else
                    score += chain * 150;
            }

            // レベルに応じた思考の揺らぎ（低レベルほどミスをする）
            if (m_level < 10)
            {
                int noiseRange = (10 - m_level) * 45;
                score += getRandom(noiseRange) - (noiseRange / 2);
            }

            if (score > bestScore)
            {
                bestScore = score;
                bestPos = i;
                bestRot = j;
                maxChainFound = chain;
            }
        }
    }

    bestChain = maxChainFound;
}

int AI::evaluatePlacement(int col, int rot)
{
    fieldProp prop = m_player->activeField->getProperties();
    int maxheight = prop.gridY;
    bool moveUp[4];
    posVectorInt tempPos[4];
    int colors[4];

    int n = 2;
    if (m_type == TRIPLET || m_type == TRIPLETR) n = 3;
    else if (m_type == QUADRUPLET || m_type == BIG) n = 4;

    for (int k = 0; k < n; k++)
    {
        moveUp[k] = false;
        for (int j = 1; j < 5; j++)
        {
            if (m_pos[k].y > m_pos[(k + j) % 4].y && m_pos[k].x == m_pos[(k + j) % 4].x)
                moveUp[k] = true;
        }
    }

    for (int k = 0; k < n; k++)
    {
        int i = 0;
        tempPos[k].x = m_pos[k].x;
        tempPos[k].y = m_pos[k].y;
        while (m_player->activeField->isEmpty(m_pos[k].x, m_pos[k].y - i) && i < maxheight)
        {
            tempPos[k].x = m_pos[k].x;
            tempPos[k].y = m_pos[k].y - i;
            i++;
        }
        if (moveUp[k]) tempPos[k].y += 1;
    }

    colors[0] = m_color1;
    colors[1] = m_color2;
    if (m_type == TRIPLETR)
    {
        colors[1] = m_color1;
        colors[2] = m_color2;
    }
    else if (m_type == BIG)
    {
        colors[0] = colors[1] = colors[2] = colors[3] = m_color1;
    }

    int score = 0;

    // 1. 窒息ペナルティ（左から3列目・4列目＝インデックス2,3を高くしすぎない）
    for (int k = 0; k < n; k++)
    {
        if (tempPos[k].y >= maxheight - 2) return -50000; // 窒息手は絶対回避
        if ((tempPos[k].x == 2 || tempPos[k].x == 3) && tempPos[k].y >= maxheight - 5)
        {
            score -= (tempPos[k].y - (maxheight - 6)) * (80 * m_level);
        }
    }

    // 2. 同色連結評価（2個〜3個繋げて連鎖の種を作る）
    int dx[4] = {-1, 1, 0, 0};
    int dy[4] = {0, 0, -1, 1};

    for (int k = 0; k < n; k++)
    {
        int cx = tempPos[k].x;
        int cy = tempPos[k].y;
        int c = colors[k];
        int sameColorNeighbors = 0;

        // 既存フィールドの隣接ぷよとの色一致チェック
        for (int d = 0; d < 4; d++)
        {
            int nx = cx + dx[d];
            int ny = cy + dy[d];
            if (nx >= 0 && nx < prop.gridX && ny >= 0 && ny < maxheight)
            {
                if (!m_player->activeField->isEmpty(nx, ny) &&
                    m_player->activeField->getColor(nx, ny) == c)
                {
                    sameColorNeighbors++;
                }
            }
        }

        // 今回落とすペア同士の隣接チェック
        for (int m = 0; m < n; m++)
        {
            if (k == m) continue;
            if (colors[m] == c && (std::abs(tempPos[m].x - cx) + std::abs(tempPos[m].y - cy) == 1))
            {
                sameColorNeighbors++;
            }
        }

        // 2連結・3連結を推奨（高レベルほど連鎖構築を重視）
        if (sameColorNeighbors == 1) score += 60 + (m_level * 15);
        else if (sameColorNeighbors == 2) score += 130 + (m_level * 25);
    }

    // 3. 地形バランス評価（端を高く、中央の窒息列を低く保つU字・階段構築）
    for (int k = 0; k < n; k++)
    {
        int x = tempPos[k].x;
        int y = tempPos[k].y;
        int idealHeight = 0;

        if (x == 0 || x == prop.gridX - 1) idealHeight = 6;
        else if (x == 1 || x == prop.gridX - 2) idealHeight = 4;
        else idealHeight = 2;

        int diff = std::abs(y - idealHeight);
        score -= diff * (10 + m_level * 3);
    }

    return score;
}

void AI::setRotation()
{
    m_pos[1].x = 0; m_pos[1].y = 0;
    m_pos[2].x = 0; m_pos[2].y = 0;
    m_pos[3].x = 0; m_pos[3].y = 0;

    if (m_type == DOUBLET || m_type == TRIPLET)
    {
        if (m_rotation == 0) { m_pos[1].x = m_pos[0].x; m_pos[1].y = m_pos[0].y + 1; }
        else if (m_rotation == 1) { m_pos[1].x = m_pos[0].x + 1; m_pos[1].y = m_pos[0].y; }
        else if (m_rotation == 2) { m_pos[1].x = m_pos[0].x; m_pos[1].y = m_pos[0].y - 1; }
        else if (m_rotation == 3) { m_pos[1].x = m_pos[0].x - 1; m_pos[1].y = m_pos[0].y; }
    }
    if (m_type == TRIPLET)
    {
        if (m_rotation == 1) { m_pos[2].x = m_pos[0].x; m_pos[2].y = m_pos[0].y + 1; }
        else if (m_rotation == 2) { m_pos[2].x = m_pos[0].x + 1; m_pos[2].y = m_pos[0].y; }
        else if (m_rotation == 3) { m_pos[2].x = m_pos[0].x; m_pos[2].y = m_pos[0].y - 1; }
        else if (m_rotation == 0) { m_pos[2].x = m_pos[0].x - 1; m_pos[2].y = m_pos[0].y; }
    }
    if (m_type == QUADRUPLET || m_type == BIG)
    {
        m_pos[1].x = m_pos[0].x + 1; m_pos[1].y = m_pos[0].y;
        m_pos[2].x = m_pos[0].x; m_pos[2].y = m_pos[0].y + 1;
        m_pos[3].x = m_pos[0].x + 1; m_pos[3].y = m_pos[0].y + 1;
    }
}

int AI::predictChain()
{
    int i = 0;
    fieldProp prop = m_player->activeField->getProperties();
    int maxheight = prop.gridY;
    bool moveUp[4];
    posVectorInt tempPos[4];
    int colors[4];

    for (int k = 0; k < 4; k++)
    {
        if (m_pos[k].x < 0 || m_pos[k].x >= prop.gridX) return 0;
    }

    int n = 2;
    if (m_type == TRIPLET || m_type == TRIPLETR)
    {
        n = 3;
        tempPos[3].x = -1; tempPos[3].y = -1;
    }
    else if (m_type == QUADRUPLET || m_type == BIG)
    {
        n = 4;
    }
    else
    {
        tempPos[2].x = -1; tempPos[2].y = -1;
        tempPos[3].x = -1; tempPos[3].y = -1;
    }

    for (int k = 0; k < n; k++)
    {
        moveUp[k] = false;
        for (int j = 1; j < 5; j++)
        {
            if (m_pos[k].y > m_pos[(k + j) % 4].y && m_pos[k].x == m_pos[(k + j) % 4].x)
                moveUp[k] = true;
        }
    }

    for (int k = 0; k < n; k++)
    {
        i = 0;
        while (m_player->activeField->isEmpty(m_pos[k].x, m_pos[k].y - i) && i < maxheight)
        {
            tempPos[k].x = m_pos[k].x;
            tempPos[k].y = m_pos[k].y - i;
            i++;
        }
        if (moveUp[k]) tempPos[k].y += 1;
    }

    colors[0] = m_color1;
    colors[1] = m_color2;
    if (m_type == TRIPLETR)
    {
        colors[1] = m_color1;
        colors[2] = m_color2;
    }
    else if (m_type == QUADRUPLET)
    {
        if (m_rotation == 0) { colors[0] = m_color2; colors[1] = m_color2; colors[2] = m_color1; colors[3] = m_color1; }
        else if (m_rotation == 1) { colors[0] = m_color2; colors[1] = m_color1; colors[2] = m_color2; colors[3] = m_color1; }
        else if (m_rotation == 2) { colors[0] = m_color1; colors[1] = m_color1; colors[2] = m_color2; colors[3] = m_color2; }
        else if (m_rotation == 3) { colors[0] = m_color1; colors[1] = m_color2; colors[2] = m_color1; colors[3] = m_color2; }
    }
    else if (m_type == BIG)
    {
        colors[0] = colors[1] = colors[2] = colors[3] = m_color1;
    }

    int out = m_player->activeField->virtualChain(tempPos, n, colors);
    return out;
}
}
