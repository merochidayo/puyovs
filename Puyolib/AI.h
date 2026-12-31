#ifndef AI_H
#define AI_H

#include "FieldProp.h"
#include "DropPattern.h"

namespace ppvs
{
class Player;
class AI
{
    public:
        AI(Player *pl);
        virtual ~AI();
        void prepare(MovePuyoType mpt,int color1,int color2);
        void findLargest();

        void setLevel(int lvl);
        int getLevel() const { return m_level; }

        int bestPos;
        int bestRot;
        int bestChain;
        int timer;
        bool pinch;

    protected:
    private:
        int predictChain();
        int evaluatePlacement(int col, int rot);
        void setRotation();
        MovePuyoType m_type;
        PosVectorInt m_pos[4];
        unsigned int m_rotation;
        int m_color1,m_color2;
        unsigned int m_bigColor;
        int m_level;

        Player *m_player;
};
}
#endif // AI_H
