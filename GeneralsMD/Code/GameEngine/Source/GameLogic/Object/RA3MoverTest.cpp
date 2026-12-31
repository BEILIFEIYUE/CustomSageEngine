// RA3MoverTest.cpp -- CustomSageEngine (rules 4, M1): ra3mover_test, the unit test of GameLogic/RA3MoverPath.h.
//   1. IDA round 15's hammer sample (hammer_three_segments_30_steps.tsv, b2; SAMPLES.md): three legs of 35 at 0, 41 and
//      141 degrees, speed 5 a step, 30 steps. The sample ran the original's sampling (691A70 / 691D70), projection
//      (69D770), speed and turning (777DC0 / 79C930 / 78D6C0) on a given polyline: 6AD3A0's arcs did not run, and its
//      harness (cpu_round15.py movement_30) stood in for 7159F0 with the segment's direction. Here RA3MoverStep::wheels
//      (79C930 and what it calls) runs each step as the harness called the original's, with that tangent; every column is
//      compared, the model conditions too. Built in; `ra3mover_test <tsv>` compares with a file.
//   2. The curve build (6AD3A0) against the Python prototype's results (~/p2tools/m1_proto.py, eleven cases): the port
//      agrees with the prototype; neither is checked against the original here (round 15 has no curve sample).
// Prints PASS / FAIL per step and case; the exit code is the number of failures.

#include "GameLogic/RA3MoverPath.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace
{

struct V3
{
	double x, y, z;
};

struct HammerRow
{
	int step;
	V3 position;
	double headingDeg, speed;
	bool brake;
	int flags, segment;
	double fraction, distance;
	unsigned mc176, mc188;
};

struct CurveCase
{
	const char *name;
	int nPoints;
	V3 points[4];
	bool cursorAtHead;
	V3 heading;
	bool hasLocomotor, fast;
	double slow, fastR, minScale, maxScale, maxTurn, turnHS;
	bool reorient, canBack;
	V3 objPos;
	int appearance;
	V3 objDir;
	int behaviorZ;
	double randomUnit;
	bool p32;
	int nNodes, cursor;
	V3 nodes[40];
};

// hammer_three_segments_30_steps.tsv (IDA round 15 b2): step, position, heading (degrees), speed, brake, flags, segment,
// fraction, path distance, model condition words 4 (Object+176) and 7 (+188)
static const HammerRow s_hammer[30] =
{
	{ 1, { 5.0, 0.0, 0.0 }, 0.0, 5.0, false, 0, 0, 0.1428571492433548, 5.000000223517418, 0x00000000, 0x00001000 },
	{ 2, { 10.0, 0.0, 0.0 }, 0.0, 5.0, false, 0, 0, 0.2857142984867096, 10.000000447034836, 0x00000000, 0x00000000 },
	{ 3, { 15.000000953674316, 0.0, 0.0 }, 0.0, 5.0, false, 0, 0, 0.428571492433548, 15.000002235174179, 0x00000000, 0x00000000 },
	{ 4, { 20.000003814697266, 0.0, 0.0 }, 0.0, 5.0, false, 0, 0, 0.571428656578064, 20.00000298023224, 0x00000000, 0x00000000 },
	{ 5, { 25.000001907348633, 0.0, 0.0 }, 0.0, 5.0, false, 0, 0, 0.7142857909202576, 25.000002682209015, 0x00000000, 0x00000000 },
	{ 6, { 30.000001907348633, 0.0, 0.0 }, 0.0, 5.0, false, 0, 0, 0.857142984867096, 30.000004470348358, 0x00000000, 0x00000000 },
	{ 7, { 35.000003814697266, 2.815500238284585e-06, 0.0 }, 18.947368179378827, 5.0, false, 0, 1, 1.3503208151632862e-07, 35.00000472612285, 0x00000000, 0x00000000 },
	{ 8, { 38.77355194091797, 3.2802984714508057, 0.0 }, 37.89473543642732, 5.0, false, 0, 1, 0.14285728335380554, 40.000004917383194, 0x00000000, 0x00000000 },
	{ 9, { 42.54710006713867, 6.560594081878662, 0.0 }, 40.99999910561365, 5.0, false, 0, 1, 0.28571444749832153, 45.000005662441254, 0x00000000, 0x00000000 },
	{ 10, { 46.320648193359375, 9.840888977050781, 0.0 }, 40.99999910561365, 5.0, false, 0, 1, 0.42857158184051514, 50.00000536441803, 0x00000000, 0x00000000 },
	{ 11, { 50.09419631958008, 13.121184349060059, 0.0 }, 40.99999910561365, 5.0, false, 0, 1, 0.5714287161827087, 55.000005066394806, 0x00000000, 0x00000000 },
	{ 12, { 53.86774444580078, 16.401479721069336, 0.0 }, 40.99999910561365, 5.0, false, 0, 1, 0.7142858505249023, 60.00000476837158, 0x00000000, 0x00000000 },
	{ 13, { 57.641292572021484, 19.681774139404297, 0.0 }, 40.99999910561365, 5.0, false, 0, 1, 0.857142984867096, 65.00000447034836, 0x00000000, 0x00000000 },
	{ 14, { 61.414833068847656, 22.962068557739258, 0.0 }, 59.94736823592772, 5.0, false, 0, 2, 1.1899741281240495e-07, 70.00000416490946, 0x00000000, 0x00000000 },
	{ 15, { 57.52910232543945, 26.108671188354492, 0.0 }, 78.89473643093433, 5.0, false, 0, 2, 0.14285728335380554, 75.0000049173832, 0x00000000, 0x00000000 },
	{ 16, { 53.64337158203125, 29.255271911621094, 0.0 }, 97.84210447906744, 5.0, false, 0, 2, 0.28571441769599915, 80.00000461935997, 0x00000000, 0x00000000 },
	{ 17, { 49.75764465332031, 32.40187454223633, 0.0 }, 116.7894728429793, 5.0, false, 0, 2, 0.428571492433548, 85.00000223517418, 0x00000000, 0x00000000 },
	{ 18, { 45.871917724609375, 35.54847717285156, 0.0 }, 135.7368400774971, 5.0, false, 0, 2, 0.5714285373687744, 89.9999988079071, 0x00000000, 0x00000000 },
	{ 19, { 41.98618698120117, 38.69507598876953, 0.0 }, 141.00000854558485, 5.0, false, 0, 2, 0.7142856121063232, 94.99999642372131, 0x00000000, 0x00000000 },
	{ 20, { 38.10045623779297, 41.8416748046875, 0.0 }, 141.00000854558485, 5.0, false, 0, 2, 0.8571426868438721, 99.99999403953552, 0x00000000, 0x00000000 },
	{ 21, { 34.21472930908203, 44.988277435302734, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 0.9999998211860657, 104.9999937415123, 0x00000000, 0x00000000 },
	{ 22, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 23, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 24, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 25, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 26, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 27, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 28, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 29, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
	{ 30, { 34.214725494384766, 44.98828125, 0.0 }, 141.00000854558485, 5.0, true, 1, 2, 1.0, 105.0, 0x00000000, 0x00000000 },
};

// generated by ~/p2tools/m1work/gen_cases.py from ~/p2tools/m1_proto.py (the Python prototype): the port must agree
static const CurveCase s_curveCases[] =
{
	{ "east r20", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 1.0, 0.0, 0.0 }, true, false, 20.0, 30.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		false, 14, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 17.824670791625977, 0.0, 0.0 },
			{ 23.290390014648438, 0.3263206481933594, 0.0 },
			{ 28.678455352783203, 1.3006401062011719, 0.0 },
			{ 33.912322998046875, 2.9091224670410156, 0.0 },
			{ 38.917625427246094, 5.128913879394531, 0.0 },
			{ 43.62326431274414, 7.928474426269531, 0.0 },
			{ 47.96238327026367, 11.268028259277344, 0.0 },
			{ 49.390830993652344, 12.509757041931152, 0.0 },
			{ 52.833038330078125, 17.161636352539062, 0.0 },
			{ 53.98677062988281, 22.832408905029297, 0.0 },
			{ 52.635833740234375, 28.45946502685547, 0.0 },
			{ 49.03337860107422, 32.98837661743164, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "north r20", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 0.0, 1.0, 0.0 }, true, false, 20.0, 30.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		false, 21, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 0.9820404052734375, 5.779882907867432, 0.0 },
			{ 3.817948341369629, 10.911070823669434, 0.0 },
			{ 8.189438819885254, 14.817671775817871, 0.0 },
			{ 13.605881690979004, 17.061237335205078, 0.0 },
			{ 19.459373474121094, 17.389965057373047, 0.0 },
			{ 25.09296417236328, 15.766955375671387, 0.0 },
			{ 29.874366760253906, 12.374369621276855, 0.0 },
			{ 32.43718338012695, 6.187184810638428, 0.0 },
			{ 32.33001708984375, 6.4459028244018555, 0.0 },
			{ 35.81919479370117, 3.4790029525756836, 0.0 },
			{ 40.26560592651367, 4.577319145202637, 0.0 },
			{ 42.51133346557617, 6.529501914978027, 0.0 },
			{ 45.999000549316406, 10.42242431640625, 0.0 },
			{ 48.418212890625, 15.055575370788574, 0.0 },
			{ 49.619354248046875, 20.142414093017578, 0.0 },
			{ 49.528133392333984, 25.368345260620117, 0.0 },
			{ 48.15019989013672, 30.410167694091797, 0.0 },
			{ 45.57076644897461, 34.95606994628906, 0.0 },
			{ 41.94935989379883, 38.72489929199219, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "west r20", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { -1.0, 0.0, 0.0 }, true, false, 20.0, 30.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		false, 26, -1, {
			{ 0.0, 0.0, 0.0 },
			{ -5.761412620544434, 0.9755897521972656, 0.0 },
			{ -10.880451202392578, 3.793585777282715, 0.0 },
			{ -14.786361694335938, 8.139793395996094, 0.0 },
			{ -17.04365348815918, 13.529624938964844, 0.0 },
			{ -17.400646209716797, 19.362136840820312, 0.0 },
			{ -15.817532539367676, 24.987030029296875, 0.0 },
			{ -12.470829963684082, 29.777149200439453, 0.0 },
			{ -7.733680248260498, 33.19841384887695, 0.0 },
			{ -2.1342556476593018, 34.86936950683594, 0.0 },
			{ 3.703129768371582, 34.60370635986328, 0.0 },
			{ 9.127632141113281, 32.431053161621094, 0.0 },
			{ 13.534442901611328, 28.593643188476562, 0.0 },
			{ 24.267221450805664, 14.296821594238281, 0.0 },
			{ 26.352148056030273, 11.519550323486328, 0.0 },
			{ 30.456539154052734, 7.908542633056641, 0.0 },
			{ 35.661155700683594, 6.236017227172852, 0.0 },
			{ 41.10077667236328, 6.780016899108887, 0.0 },
			{ 45.87110137939453, 9.450104713439941, 0.0 },
			{ 47.5216064453125, 10.884868621826172, 0.0 },
			{ 50.89765548706055, 15.053942680358887, 0.0 },
			{ 52.644195556640625, 20.12626838684082, 0.0 },
			{ 52.550575256347656, 25.490047454833984, 0.0 },
			{ 50.628074645996094, 30.498329162597656, 0.0 },
			{ 47.10858154296875, 34.54704284667969, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "south r8", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 0.0, -1.0, 0.0 }, true, false, 8.0, 30.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		false, 17, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 1.4871931076049805, -4.645788192749023, 0.0 },
			{ 5.395837783813477, -7.564280033111572, 0.0 },
			{ 10.272704124450684, -7.670385360717773, 0.0 },
			{ 22.6363525390625, -3.8351926803588867, 0.0 },
			{ 31.585378646850586, -1.059213638305664, 0.0 },
			{ 34.81895065307617, 0.32505226135253906, 0.0 },
			{ 37.698184967041016, 2.3454952239990234, 0.0 },
			{ 40.21653366088867, 4.534664154052734, 0.0 },
			{ 44.127586364746094, 8.90017032623291, 0.0 },
			{ 46.840476989746094, 14.09576416015625, 0.0 },
			{ 48.18743133544922, 19.80012321472168, 0.0 },
			{ 48.08513641357422, 25.660457611083984, 0.0 },
			{ 46.5399284362793, 31.314332962036133, 0.0 },
			{ 43.647361755371094, 36.41208267211914, 0.0 },
			{ 39.58633804321289, 40.63843536376953, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "reorient fails", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 0.0, 1.0, 0.0 }, true, false, 20.0, 30.0, 1.0, 1.0, 0.5, 3.141592653589793, true, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		true, 14, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 17.824670791625977, 0.0, 0.0 },
			{ 23.290390014648438, 0.3263206481933594, 0.0 },
			{ 28.678455352783203, 1.3006401062011719, 0.0 },
			{ 33.912322998046875, 2.9091224670410156, 0.0 },
			{ 38.917625427246094, 5.128913879394531, 0.0 },
			{ 43.62326431274414, 7.928474426269531, 0.0 },
			{ 47.96238327026367, 11.268028259277344, 0.0 },
			{ 49.390830993652344, 12.509757041931152, 0.0 },
			{ 52.833038330078125, 17.161636352539062, 0.0 },
			{ 53.98677062988281, 22.832408905029297, 0.0 },
			{ 52.635833740234375, 28.45946502685547, 0.0 },
			{ 49.03337860107422, 32.98837661743164, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "cursor rebuild", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, true, { 1.0, 0.0, 0.0 }, true, false, 20.0, 30.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		false, 16, 0, {
			{ 0.0, 0.0, 0.0 },
			{ 35.0, 0.0, 0.0 },
			{ 61.41483688354492, 22.962066650390625, 0.0 },
			{ 66.95328521728516, 23.86159324645996, 0.0 },
			{ 71.92235565185547, 26.46770477294922, 0.0 },
			{ 75.81121826171875, 30.51248550415039, 0.0 },
			{ 78.2200927734375, 35.58011245727539, 0.0 },
			{ 78.90132904052734, 41.14962387084961, 0.0 },
			{ 77.78489685058594, 46.6484489440918, 0.0 },
			{ 74.98556518554688, 51.511295318603516, 0.0 },
			{ 70.7911148071289, 55.238243103027344, 0.0 },
			{ 65.63275909423828, 57.44615173339844, 0.0 },
			{ 60.04078674316406, 57.908042907714844, 0.0 },
			{ 54.59006881713867, 56.5764274597168, 0.0 },
			{ 44.40239715576172, 50.78235626220703, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "random scale", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 0.0, 1.0, 0.0 }, true, false, 20.0, 30.0, 0.5, 1.5, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.25,
		false, 20, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 1.0099411010742188, 5.410937309265137, 0.0 },
			{ 3.9037656784057617, 10.093244552612305, 0.0 },
			{ 8.291797637939453, 13.416407585144043, 0.0 },
			{ 13.583146095275879, 14.93293285369873, 0.0 },
			{ 19.06528663635254, 14.43860912322998, 0.0 },
			{ 24.000001907348633, 11.999998092651367, 0.0 },
			{ 29.5, 5.999999046325684, 0.0 },
			{ 30.982337951660156, 4.382907867431641, 0.0 },
			{ 35.136810302734375, 2.413137435913086, 0.0 },
			{ 39.48728942871094, 3.9007396697998047, 0.0 },
			{ 41.8156623840332, 5.924762725830078, 0.0 },
			{ 45.431678771972656, 9.960948944091797, 0.0 },
			{ 47.939918518066406, 14.764604568481445, 0.0 },
			{ 49.185264587402344, 20.038644790649414, 0.0 },
			{ 49.09069061279297, 25.45689582824707, 0.0 },
			{ 47.662044525146484, 30.684261322021484, 0.0 },
			{ 44.98768615722656, 35.39745330810547, 0.0 },
			{ 41.233009338378906, 39.30498504638672, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "fast, hs limit", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 0.0, 1.0, 0.0 }, true, true, 20.0, 12.0, 1.0, 1.0, 2.0, 1.0, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		false, 11, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 27.148418426513672, 0.0, 0.0 },
			{ 32.110145568847656, 0.5945796966552734, 0.0 },
			{ 36.79091262817383, 2.344644546508789, 0.0 },
			{ 40.9256591796875, 5.151097297668457, 0.0 },
			{ 50.621700286865234, 13.579734802246094, 0.0 },
			{ 53.71154022216797, 17.755409240722656, 0.0 },
			{ 54.74716567993164, 22.845678329467773, 0.0 },
			{ 53.53451919555664, 27.896703720092773, 0.0 },
			{ 50.300838470458984, 31.96200180053711, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "no locomotor", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 0.0, 1.0, 0.0 }, false, false, 0.0, 0.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 0, 0.5,
		false, 10, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 28.457015991210938, 1.9073486328125e-06, 0.0 },
			{ 32.59178924560547, 0.4954833984375, 0.0 },
			{ 36.492427825927734, 1.9538707733154297, 0.0 },
			{ 39.93804931640625, 4.2925825119018555, 0.0 },
			{ 52.42055892944336, 15.14345932006836, 0.0 },
			{ 55.48845672607422, 19.990150451660156, 0.0 },
			{ 55.38835144042969, 25.725341796875, 0.0 },
			{ 52.153175354003906, 30.462013244628906, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
	{ "backing up", 3, { { 0.0, 0.0, 0.0 }, { 100.0, 0.0, 0.0 }, { 100.0, 100.0, 0.0 } }, false, { -1.0, 0.0, 0.0 }, true, false, 10.0, 20.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, true, { 0.0, 0.0, 0.0 }, 1, { -1.0, 0.0, 0.0 }, 0, 0.5,
		false, 20, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 5.530487060546875, 0.7798614501953125, 0.0 },
			{ 10.62967300415039, 3.0586280822753906, 0.0 },
			{ 14.89989185333252, 6.658591270446777, 0.0 },
			{ 18.00812339782715, 11.298996925354004, 0.0 },
			{ 19.711971282958984, 16.61795997619629, 0.0 },
			{ 20.428897857666016, 11.311071395874023, 0.0 },
			{ 22.528276443481445, 6.384650230407715, 0.0 },
			{ 25.859600067138672, 2.1918792724609375, 0.0 },
			{ 30.184036254882812, -0.9666481018066406, 0.0 },
			{ 35.19155502319336, -2.8644886016845703, 0.0 },
			{ 40.52315139770508, -3.3655834197998047, 0.0 },
			{ 81.12992095947266, -1.0677871704101562, 0.0 },
			{ 86.08030700683594, -0.1530742645263672, 0.0 },
			{ 90.64545440673828, 1.96881103515625, 0.0 },
			{ 94.5361328125, 5.163430213928223, 0.0 },
			{ 97.50584411621094, 9.22838020324707, 0.0 },
			{ 99.36642456054688, 13.90611743927002, 0.0 },
			{ 100.0, 18.9002685546875, 0.0 },
			{ 100.0, 100.0, 0.0 },
		} },
	{ "behaviorZ 9", 4, { { 0.0, 0.0, 0.0 }, { 35.0, 0.0, 0.0 }, { 61.41483530779702, 22.962066014667755, 0.0 }, { 34.21472665680304, 44.98827970141207, 0.0 } }, false, { 0.0, -1.0, 0.0 }, true, false, 8.0, 30.0, 1.0, 1.0, 3.141592653589793, 3.141592653589793, false, false, { 0.0, 0.0, 0.0 }, 1, { 1.0, 0.0, 0.0 }, 9, 0.5,
		false, 17, -1, {
			{ 0.0, 0.0, 0.0 },
			{ 1.4871931076049805, -4.645788192749023, 0.0 },
			{ 5.395837783813477, -7.564280033111572, 0.0 },
			{ 10.272704124450684, -7.670385360717773, 0.0 },
			{ 22.6363525390625, -3.8351926803588867, 0.0 },
			{ 31.585378646850586, -1.059213638305664, 0.0 },
			{ 34.81895065307617, 0.32505226135253906, 0.0 },
			{ 37.698184967041016, 2.3454952239990234, 0.0 },
			{ 40.21653366088867, 4.534664154052734, 0.0 },
			{ 44.127586364746094, 8.90017032623291, 0.0 },
			{ 46.840476989746094, 14.09576416015625, 0.0 },
			{ 48.18743133544922, 19.80012321472168, 0.0 },
			{ 48.08513641357422, 25.660457611083984, 0.0 },
			{ 46.5399284362793, 31.314332962036133, 0.0 },
			{ 43.647361755371094, 36.41208267211914, 0.0 },
			{ 39.58633804321289, 40.63843536376953, 0.0 },
			{ 34.214725494384766, 44.98828125, 0.0 },
		} },
};

/// the sample's environment: flat open ground, the fixed random draw of a case
class TestEnv : public RA3MoverEnv
{
public:
	double unit = 0.5;
	virtual double randomUnit() override { return unit; }
	virtual int classifyLayer(const RA3MoverVec &p, int nodeLayer) override { return 1; }	// (the harness's stub)
};

std::vector<HammerRow> loadTsv(const char *path)
{
	std::vector<HammerRow> rows;
	FILE *f = fopen(path, "rb");
	if (!f)
	{
		printf("FAIL cannot read %s\n", path);
		return rows;
	}
	char line[1024];
	bool header = true;
	while (fgets(line, sizeof(line), f))
	{
		if (header)
		{
			header = false;
			continue;
		}
		HammerRow r = {};
		char brake[16] = {};
		if (sscanf(line, "%d\t[%lf,%lf,%lf]\t%lf\t%lf\t%15s\t%d\t%d\t%lf\t%lf\t%x\t%x", &r.step, &r.position.x, &r.position.y,
				&r.position.z, &r.headingDeg, &r.speed, brake, &r.flags, &r.segment, &r.fraction, &r.distance, &r.mc176, &r.mc188) == 13)
		{
			r.brake = strcmp(brake, "True") == 0;
			rows.push_back(r);
		}
	}
	fclose(f);
	return rows;
}

/// the sample's harness, step by step: 691A70 (its goal 5 ahead), then 79C930 (RA3MoverStep::wheels: 79C870, 6FAD50,
/// 777DC0's speed, braking and path part, 78D6C0 with the segment's tangent), the locomotor's matrix onto the object
int runHammer(const std::vector<HammerRow> &want, const char *source)
{
	printf("== hammer sample (%s): %d steps\n", source, (int)want.size());
	const double rad = 3.14159265358979323846 / 180.0, deg = 180.0 / 3.14159265358979323846;
	// (as the harness: the corners in double, each written as float)
	const double x2 = 35 + 35 * cos(41 * rad), y2 = 35 * sin(41 * rad);
	RA3MoverVec pts[4] = { { 0, 0, 0 }, { 35, 0, 0 } };
	pts[2] = { (float)x2, (float)y2, 0 };
	pts[3] = { (float)(x2 + 35 * cos(141 * rad)), (float)(y2 + 35 * sin(141 * rad)), 0 };
	RA3MoverPath path;
	path.setPolyline(pts, nullptr, 4);
	path.setCursor(path.head(), 0.0f);
	TestEnv env;
	// the harness's template and locomotor (Speed 75: 5 a step; 0.01 s to accelerate and to brake; a whole turn in 1.25 s;
	// AccDecTrigger 0.75, WalkDistance 0; ClampOrientationToPathTangent; TREADS; Loc40 / Loc44 999999)
	RA3StepParams p;
	p.appearance = RA3_APP_TREADS;
	p.maxSpeed = 5.0f;
	p.accelSeconds = 0.01f;
	p.brakeSeconds = 0.01f;
	p.accelCap = 999999.0f;
	p.brakeCap = 999999.0f;
	p.turnSeconds = 1.25f;
	p.minSpeed = 0.0f;
	p.accDecTrigger = 0.75f;
	p.walkDistance = 0.0f;
	p.clamp = true;
	p.turnThreshold = (float)(15 * rad);
	p.segmentTangent = true;
	RA3MoverLoco loco;
	RA3StepObject obj;
	int fails = 0, exact = 0;
	double prevDistance = 0.0;
	for (int n = 0; n < (int)want.size() && n < 30; ++n)
	{
		const double remaining = n == 0 ? 105.0 : 105.0 - prevDistance;
		const float a4 = (float)(remaining > 0.0 ? remaining : 0.0);
		const RA3PathSample goal = path.sampleAhead(5.0f, env);	// (the harness's 691A70: the goal 5 ahead)
		RA3MoverStep::wheels(path, loco, p, obj, goal.pos, a4, 5.0f, env);
		// (the harness: the locomotor's matrix copied to the object; its angle from the matrix)
		const double hd = DetMath::atan2((double)loco.m10, (double)loco.m00);
		obj.pos = loco.pos;
		obj.dir.x = loco.m00;
		obj.dir.y = loco.m10;
		obj.angle = (float)hd;
		const float speed = loco.speed;
		const int flags = (int)loco.flags;
		const unsigned mc176 = loco.walking ? 0x100000u : 0u, mc188 = (loco.accelerate ? 0x1000u : 0u) | (loco.decelerate ? 0x2000u : 0u);
		const RA3MoverPath::Step st = { { -1, loco.pos, 0 }, { -1, loco.candidate, 0 }, false };
		const int seg = path.nodeIndexInPath(path.cursor());
		const double distance = 35.0 * (seg < 3 ? seg : 3) + (seg < 3 ? 35.0 * (double)path.fraction() : 0.0);
		prevDistance = distance;
		// compare
		const HammerRow &w = want[n];
		const double dp = std::fmax(std::fabs(st.pose.pos.x - w.position.x),
			std::fmax(std::fabs(st.pose.pos.y - w.position.y), std::fabs(st.pose.pos.z - w.position.z)));
		const double df = std::fabs((double)path.fraction() - w.fraction);
		const double headingDeg = hd * deg;	// (as Python's math.degrees)
		const double dh = std::fabs(headingDeg - w.headingDeg);
		const double dd = std::fabs(distance - w.distance);
		const bool ok = dp <= 1e-4 && df <= 1e-6 && dh <= 1e-3 && dd <= 1e-4 && seg == w.segment && (bool)(flags & 1) == w.brake &&
			flags == w.flags && std::fabs((double)speed - w.speed) <= 1e-6 && mc176 == w.mc176 && mc188 == w.mc188;
		const bool same = st.pose.pos.x == (float)w.position.x && st.pose.pos.y == (float)w.position.y &&
			st.pose.pos.z == (float)w.position.z && path.fraction() == (float)w.fraction && headingDeg == w.headingDeg;
		if (same)
			++exact;
		if (!ok)
			++fails;
		printf("step %2d %s%s pos (%.9g, %.9g, %.9g) seg %d frac %.9g heading %.10g speed %g brake %d mc %06X %04X", w.step,
			ok ? "PASS" : "FAIL", same ? " (bit-exact)" : "", st.pose.pos.x, st.pose.pos.y, st.pose.pos.z, seg, path.fraction(), headingDeg,
			speed, flags & 1, mc176, mc188);
		if (!ok)
			printf("  | want (%.9g, %.9g, %.9g) seg %d frac %.9g heading %.9g speed %g brake %d mc %06X %04X; |dpos| %.3g", w.position.x,
				w.position.y, w.position.z, w.segment, w.fraction, w.headingDeg, w.speed, (int)w.brake, w.mc176, w.mc188, dp);
		printf("\n");
	}
	printf("hammer: %d of %d steps pass, %d bit-exact\n", (int)want.size() - fails, (int)want.size(), exact);
	return fails;
}

int runCurves()
{
	int fails = 0;
	const int count = (int)(sizeof(s_curveCases) / sizeof(s_curveCases[0]));
	printf("== curve build (6AD3A0) against the Python prototype: %d cases\n", count);
	for (int c = 0; c < count; ++c)
	{
		const CurveCase &k = s_curveCases[c];
		RA3MoverVec pts[4];
		for (int i = 0; i < k.nPoints; ++i)
			pts[i] = { (float)k.points[i].x, (float)k.points[i].y, (float)k.points[i].z };
		RA3MoverPath path;
		path.setPolyline(pts, nullptr, k.nPoints);
		path.setCursor(k.cursorAtHead ? path.head() : -1, 0.0f);
		RA3CurveParams prm;
		prm.heading = { (float)k.heading.x, (float)k.heading.y, (float)k.heading.z };
		prm.hasLocomotor = k.hasLocomotor;
		prm.fast = k.fast;
		prm.slowTurnRadius = (float)k.slow;
		prm.fastTurnRadius = (float)k.fastR;
		prm.minRandomTurnRadiusScale = (float)k.minScale;
		prm.maxRandomTurnRadiusScale = (float)k.maxScale;
		prm.maxTurnWithoutReform = (float)k.maxTurn;
		prm.turnThresholdHS = (float)k.turnHS;
		prm.reorientIfTurnTooSharp = k.reorient;
		prm.canMoveBackward = k.canBack;
		prm.appearance = k.appearance;
		prm.behaviorZ = k.behaviorZ;
		prm.objectPos = { (float)k.objPos.x, (float)k.objPos.y, (float)k.objPos.z };
		prm.objectDir = { (float)k.objDir.x, (float)k.objDir.y, (float)k.objDir.z };
		TestEnv env;
		env.unit = k.randomUnit;
		path.buildCurve(prm, env);
		const int n = path.countNodes();
		bool ok = n == k.nNodes && path.reorientPending() == k.p32 && path.nodeIndexInPath(path.cursor()) == k.cursor;
		double worst = 0.0;
		int exactNodes = 0, i = 0;
		for (int nd = path.head(); nd >= 0 && i < k.nNodes; nd = path.node(nd).next, ++i)
		{
			const RA3MoverVec &p = path.node(nd).pos;
			const double d = std::fmax(std::fabs(p.x - k.nodes[i].x), std::fmax(std::fabs(p.y - k.nodes[i].y), std::fabs(p.z - k.nodes[i].z)));
			worst = std::fmax(worst, d);
			if (p.x == (float)k.nodes[i].x && p.y == (float)k.nodes[i].y && p.z == (float)k.nodes[i].z)
				++exactNodes;
		}
		if (worst > 1e-3)
			ok = false;
		if (!ok)
			++fails;
		printf("curve %-16s %s nodes %d (want %d) Path32 %d (want %d) cursor %d (want %d) worst %.3g, %d bit-exact\n", k.name,
			ok ? "PASS" : "FAIL", n, k.nNodes, (int)path.reorientPending(), (int)k.p32, path.nodeIndexInPath(path.cursor()), k.cursor,
			worst, exactNodes);
	}
	return fails;
}

}	// namespace

int main(int argc, char **argv)
{
	int fails = 0;
	if (argc > 1)
	{
		const std::vector<HammerRow> rows = loadTsv(argv[1]);
		fails += rows.size() == 30 ? runHammer(rows, argv[1]) : 1;
	}
	else
		fails += runHammer(std::vector<HammerRow>(s_hammer, s_hammer + 30), "built in");
	fails += runCurves();
	printf("%s: %d failure(s)\n", fails ? "FAIL" : "PASS", fails);
	return fails;
}
