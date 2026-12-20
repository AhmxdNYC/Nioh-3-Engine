// gold_bar_calc.h - pure rules of Training's GoldKiBar passive learner, shared by Training (training_gold_ki.h, the learner) and the
// Combat tool (tools/combat/rush_kicolor_calc.h + its test). 2.0.16-test11: the learner only takes bar-shaped elements (the boss Ki
// bar is 881 x 12 = 73:1; the mis-picks were 4.5:1 to 35:1), and while a Boss Rush owns the bar it neither learns nor paints.
#ifndef N3_GOLD_BAR_CALC_H
#define N3_GOLD_BAR_CALC_H
#define N3GOLD_MIN_ASPECT 40   // max width / height of a learned Ki bar element (the boss Ki bar: 73:1)
static inline int N3GoldBarShape(float maxW, float h) { return h > 0.0f && maxW >= (float)N3GOLD_MIN_ASPECT * h; }
static inline int N3GoldLearnOn(int rushOwns) { return !rushOwns; }
#endif
