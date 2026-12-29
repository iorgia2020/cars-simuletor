#include "story/Story.h"
#include <algorithm>
#include <array>
#include <iterator>

namespace gcs {

namespace {
using K = StoryKind;
constexpr Who N = Who::Nobody, Y = Who::You, S = Who::Stelios, D = Who::Dina, A = Who::Aris, V = Who::Vlachou, B = Who::Nikitas, T = Who::Tasos, L = Who::Leonidas, R = Who::Rea;
enum { kClear, kFair, kCloudy, kOvercast, kDrizzle, kRain }; // the first of enum class Weather, checked in ActivityTest.cpp

std::vector<StoryMission> make() {
    std::vector<StoryMission> m;
    auto add = [&](const char* id, const char* greek, const char* english, const char* goal, const char* goalEnglish, K kind, double x, double z, double toX, double toZ, float hour, int weather, int money, int xp) -> StoryMission& {
        StoryMission q{id, greek, english, goal, goalEnglish, kind, x, z, toX, toZ, hour, weather, money, xp};
        m.push_back(std::move(q));
        return m.back();
    };

    // ---------------------------------------------------------------- 1. The return
    {
        StoryMission& q = add("return", "Καλώς ήρθες", "Welcome back", "Πήγαινε τον Στέλιο στο συνεργείο", "Take Stelios to the workshop", K::Drive, -30691, 51042, 0, 0, 19.9f, kFair, 400, 250);
        q.before.actors = {{S, 0.5f, 3.0f, 0}, {Y, -0.7f, 2.4f, 180}};
        q.before.lines = {
            {N, "Πειραιάς, Πασαλιμάνι. Τρία χρόνια μετά.", "Piraeus, Zea marina. Three years later."},
            {N, "Ο αδερφός σου, ο Νικήτας, ήταν ο πιο γρήγορος οδηγός της Αθήνας. Μια νύχτα, στη Συγγρού, τα φρένα του δεν έπιασαν. Μετά το νοσοκομείο χάθηκε. Κανείς δεν ξέρει πού.",
             "Your brother Nikitas was the fastest driver in Athens. One night on Syngrou his brakes failed. After the hospital he disappeared. Nobody knows where to."},
            {S, "Μικρέ! Δεν το πιστεύω. Ίδιος ο αδερφός σου.", "Kid! I can't believe it. The very image of your brother."},
            {Y, "Γεια σου, μάστορα. Γύρισα να μάθω τι έγινε εκείνη τη νύχτα.", "Hello, master. I came back to find out what happened that night."},
            {S, "Τα φρένα δεν σπάνε μόνα τους. Και το αμάξι του, η M3, το έχει τώρα ο Άρης. Το κέρδισε, λέει.", "Brakes don't break by themselves. And his car, the M3, belongs to Aris now. He won it, he says."},
            {Y, "Ο βασιλιάς της Συγγρού.", "The king of Syngrou."},
            {S, "Δεν του μιλάς έτσι απλά. Πρώτα πρέπει να μάθουν όλοι το όνομά σου. Πάμε στο συνεργείο, θα σου πω στον δρόμο.", "You don't just walk up to him. First everybody has to learn your name. Drive to the workshop, I'll tell you on the way."}};
        q.radio = {{0.04f, {S, "Αυτοί που μετράνε στους δρόμους λέγονται «Οι Οκτώ». Ο Άρης είναι ο πρώτος.", "The ones who count in the streets are called “The Eight”. Aris is number one."}},
                   {0.32f, {S, "Ο Νικήτας ήταν ένα βήμα πριν τον νικήσει. Εκείνη τη νύχτα θα τον έριχνε.", "Nikitas was one step from beating him. That night he would have brought him down."}},
                   {0.62f, {Y, "Και μετά;", "And then?"}},
                   {0.70f, {S, "Μετά… τίποτα. Εγώ έφτιαχνα το αμάξι του, μικρέ. Δεν το ξεχνάω ποτέ.", "Then… nothing. I looked after his car, kid. I never forget it."}}};
        q.after.actors = {{S, 0.6f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{S, "Εδώ είμαστε. Το συνεργείο μου είναι και δικό σου σπίτι.", "Here we are. My workshop is your home too."},
                         {S, "Απόψε έχει κόντρα στη Συγγρού. Μικρά ψάρια. Αν τα φας, θα σε προσέξουν τα μεγάλα.", "There is a race on Syngrou tonight. Small fish. Eat them, and the big ones will notice."}};
    }
    {
        StoryMission& q = add("first_night", "Το πρώτο βράδυ", "The first night", "Τερμάτισε πρώτος", "Finish first", K::Race, -24186, 48271, -27000, 52300, 22.4f, kClear, 900, 350);
        q.rivals = 3, q.skill = 0.30f, q.pace = 1.06f;
        q.before.actors = {{D, 0.9f, 3.2f, -10}, {Y, -0.7f, 2.6f, 175}};
        q.before.cars = {{"mini_cooper_s_2021", 4, 3.1f, 1.5f, 8}};
        q.before.lines = {{N, "Λεωφόρος Συγγρού, δέκα και μισή το βράδυ.", "Syngrou Avenue, half past ten at night."},
                          {D, "Με αυτό το αμάξι ήρθες; Θάρρος έχεις, δεν λέω.", "You came with this car? You have courage, I'll give you that."},
                          {Y, "Το αμάξι δεν ξέρει ότι είναι αργό. Μην του το πεις.", "The car doesn't know it's slow. Don't tell it."},
                          {D, "Είμαι η Ντίνα. Όγδοη στους Οκτώ. Κέρδισε απόψε, και ίσως θυμηθώ το όνομά σου.", "I'm Dina. Number eight of The Eight. Win tonight and I may remember your name."}};
        q.radio = {{0.10f, {S, "Στην ευθεία κρατιέσαι στην ουρά τους. Στις στροφές βγαίνεις μπροστά.", "On the straight you stay on their tail. In the bends you go past."}},
                   {0.85f, {S, "Λίγο ακόμα, μικρέ!", "A little more, kid!"}}};
        q.after.actors = {{D, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{D, "Κάπου το έχω ξαναδεί αυτό το στυλ. Πώς σε λένε;", "I have seen this style before. What's your name?"},
                         {Y, "Είμαι ο αδερφός του Νικήτα.", "I'm Nikitas' brother."},
                         {D, "…Μην το λες δυνατά. Φύγε, ακούω σειρήνες!", "…Don't say that out loud. Go, I hear sirens!"}};
    }
    {
        StoryMission& q = add("blue_lights", "Μπλε φώτα", "Blue lights", "Χάσε την αστυνομία", "Lose the police", K::Escape, -27300, 52500, 0, 0, 22.8f, kClear, 500, 300);
        q.heat = 1;
        q.before.lines = {{V, "Σε όλα τα οχήματα. Παράνομος αγώνας στη Συγγρού. Ένα αυτοκίνητο φεύγει προς την παραλία.", "All units. Illegal race on Syngrou. One car is heading for the coast."},
                          {S, "Μικρέ, σε έχουν δει. Στρίψε στα στενά. Τα περιπολικά είναι βαριά στις στροφές.", "Kid, they have seen you. Turn into the narrow streets. Patrol cars are heavy in the bends."}};
        q.radio = {{0.25f, {V, "Μην τον χάσετε. Θέλω να μάθω ποιος είναι.", "Don't lose him. I want to know who he is."}}};
        q.after.lines = {{V, "Μπράβο. Χρόνια έχει να μου ξεφύγει κάποιος έτσι.", "Well done. It has been years since anybody got away from me like that."},
                         {Y, "Ποια μιλάει;", "Who is this?"},
                         {V, "Υπαστυνόμος Βλάχου. Εγώ είχα την υπόθεση του αδερφού σου. Θα τα ξαναπούμε.", "Lieutenant Vlachou. I had your brother's case. We'll talk again."}};
    }
    {
        StoryMission& q = add("notebook", "Το τετράδιο", "The notebook", "Φτάσε στην αποθήκη πριν κλείσει", "Reach the storeroom before it closes", K::Drive, -23643, 45725, -18678, 40368, 20.6f, kCloudy, 700, 350);
        q.limit = 0.78f;
        q.before.actors = {{S, 0.6f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.lines = {{S, "Βρήκα κάτι. Ο Νικήτας νοίκιαζε μια αποθήκη δίπλα στο Ολυμπιακό Στάδιο. Πλήρωσε για τρία χρόνια.", "I found something. Nikitas rented a storeroom beside the Olympic Stadium. He paid for three years."},
                          {Y, "Και πότε τελειώνουν;", "And when do they end?"},
                          {S, "Απόψε. Σε λίγο την αδειάζουν και πετάνε ό,τι έχει μέσα. Τρέχα!", "Tonight. Soon they clear it and throw everything away. Run!"}};
        q.radio = {{0.45f, {S, "Κρατούσε ένα μαύρο τετράδιο. Έγραφε τα πάντα εκεί. Αν είναι μέσα, το θέλω… δηλαδή, το θέλουμε.", "He kept a black notebook. He wrote everything in it. If it's in there, I want it… I mean, we want it."}}};
        q.after.actors = {{Y, 0.2f, 2.7f, 160}};
        q.after.lines = {{N, "Κάτω από μια παλιά φόρμα, ένα μαύρο τετράδιο. Οκτώ ονόματα. Δίπλα στο καθένα, ένα ποσό.", "Under old overalls, a black notebook. Eight names. Beside each one, a sum of money."},
                         {Y, "Ο Άρης δεν κερδίζει τους αγώνες. Τους αγοράζει.", "Aris doesn't win the races. He buys them."},
                         {N, "Μόνο δίπλα σε ένα όνομα δεν υπάρχει ποσό: Ντίνα. Μια σημείωση: «Είδε κάποιον κάτω από το αμάξι».", "Only one name has no sum beside it: Dina. A note: “She saw somebody under the car”."}};
    }

    // ---------------------------------------------------------------- 2. Dina
    {
        StoryMission& q = add("coast", "Η παραλιακή", "The coast road", "Τερμάτισε πρώτος", "Finish first", K::Race, -5966, 74762, -9500, 70800, 18.6f, kClear, 1300, 400);
        q.rivals = 4, q.skill = 0.36f, q.pace = 1.03f;
        q.before.actors = {{D, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.cars = {{"mini_cooper_s_2021", 4, 3.2f, 1.0f, 0}};
        q.before.lines = {{N, "Παλαιά Φώκαια. Ο δρόμος δίπλα στη θάλασσα.", "Palaia Fokaia. The road beside the sea."},
                          {Y, "Ντίνα, πρέπει να μιλήσουμε. Για εκείνη τη νύχτα.", "Dina, we have to talk. About that night."},
                          {D, "Εδώ μιλάνε μόνο όσοι τρέχουν. Απόψε κατεβαίνουν τέσσερις δικοί μου. Νίκησέ τους και θα σου δώσω έναν αγώνα μαζί μου.", "Here only those who race may talk. Four of mine drive today. Beat them and you get a race against me."}};
        q.radio = {{0.5f, {D, "Δεν τα πας άσχημα. Η επόμενη στροφή κλείνει, πρόσεχε.", "Not bad. The next bend tightens, watch out."}}};
        q.after.actors = {{D, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{D, "Εντάξει. Αύριο, εδώ. Εσύ κι εγώ. Αν κερδίσεις, θα σου πω τι είδα.", "All right. Tomorrow, here. You and me. If you win, I'll tell you what I saw."}};
    }
    {
        StoryMission& q = add("dina", "Εσύ κι εγώ", "You and me", "Νίκησε την Ντίνα", "Beat Dina", K::Duel, -5728, 74361, -7622, 73128, 20.3f, kFair, 2200, 600);
        q.rival = D, q.rivalCar = "mini_cooper_s_2021", q.skill = 0.44f, q.pace = 1.0f;
        q.before.actors = {{D, 0.9f, 3.0f, -5}, {Y, -0.7f, 2.5f, 180}};
        q.before.cars = {{"mini_cooper_s_2021", 4, 3.2f, 0.5f, 0}};
        q.before.lines = {{D, "Αυτόν τον δρόμο μού τον έμαθε ο πατέρας μου. Κάθε πέτρα του την ξέρω.", "My father taught me this road. I know every stone of it."},
                          {Y, "Εμένα μου έμαθε να οδηγώ ο Νικήτας.", "I was taught to drive by Nikitas."},
                          {D, "Τότε ξέρεις τι σε περιμένει. Στο τρία.", "Then you know what's coming. On three."}};
        q.radio = {{0.35f, {D, "Ακόμα εκεί είσαι; Ωραία. Μου είχε λείψει αυτό.", "Still there? Good. I have missed this."}}, {0.8f, {S, "Τώρα, μικρέ! Μην της αφήνεις χώρο!", "Now, kid! Leave her no room!"}}};
        q.after.actors = {{D, 0.7f, 2.9f, 0}, {Y, -0.6f, 2.4f, 180}};
        q.after.lines = {{D, "Έχασα. Και χαίρομαι, το πιστεύεις;", "I lost. And I'm glad, can you believe it?"},
                         {D, "Εκείνη τη νύχτα είδα κάποιον κάτω από την M3. Φορούσε φόρμα μηχανικού. Δεν είδα πρόσωπο.", "That night I saw somebody under the M3. He wore a mechanic's overalls. I saw no face."},
                         {Y, "Μηχανικός του Άρη;", "Aris' mechanic?"},
                         {D, "Έτσι νόμιζα. Ο Άρης έχει έναν δικό του που κουβαλάει τα λεφτά. Λευκή Mercedes. Κάθε Πέμπτη κατεβαίνει την παραλία.", "So I thought. Aris has a man who carries the money. A white Mercedes. Every Thursday it goes down the coast."}};
    }
    {
        StoryMission& q = add("white_mercedes", "Η λευκή Mercedes", "The white Mercedes", "Ακολούθησέ την χωρίς να σε καταλάβει", "Follow it without being noticed", K::Tail, -22900, 56300, -19600, 61600, 21.6f, kClear, 1500, 450);
        q.rival = N, q.rivalCar = "mercedes_c200_coupe_2017", q.skill = 0.1f, q.limit = 18;
        q.before.actors = {{D, 0.6f, 2.8f, 0}, {Y, -0.7f, 2.4f, 180}};
        q.before.lines = {{D, "Να την. Μείνε πίσω της, ούτε πολύ κοντά ούτε πολύ μακριά. Αν σε δει, τελείωσε.", "There it is. Stay behind it, not too close and not too far. If he sees you, it's over."},
                          {Y, "Πάω. Κράτα το τηλέφωνο ανοιχτό.", "I'm going. Keep your phone on."}};
        q.radio = {{0.3f, {D, "Κατεβαίνει προς Βουλιαγμένη. Εκεί έχει γκαράζ ο Άρης;", "He's heading for Vouliagmeni. Does Aris have a garage there?"}}, {0.7f, {Y, "Κόβει ταχύτητα. Κάπου εδώ είναι.", "He's slowing down. It's somewhere here."}}};
        q.after.actors = {{Y, -0.4f, 2.6f, 200}};
        q.after.cars = {{"bmw_m3_e46_2003", 1, 0.4f, 11.5f, 25}};
        q.after.seen = 0;
        q.after.lines = {{N, "Στο τέλος του δρόμου, έξω από ένα κλειστό γκαράζ: η M3 του Νικήτα.", "At the end of the road, outside a closed garage: Nikitas' M3."},
                         {Y, "Την κρατάει σαν τρόπαιο.", "He keeps it like a trophy."},
                         {A, "Ποιος είσαι εσύ; Πιάστε τον!", "Who are you? Get him!"}};
    }
    {
        StoryMission& q = add("vouliagmeni", "Νύχτα στη Βουλιαγμένη", "Night in Vouliagmeni", "Χάσε την αστυνομία", "Lose the police", K::Escape, -19900, 60900, 0, 0, 22.2f, kClear, 1200, 450);
        q.heat = 2;
        q.before.lines = {{D, "Φώναξε την αστυνομία! Ο ίδιος ο Άρης! Έχει ανθρώπους παντού, φύγε από εκεί!", "He called the police! Aris himself! He has people everywhere, get out of there!"}};
        q.radio = {{0.3f, {V, "Εσύ πάλι. Τι δουλειά έχεις εσύ στο γκαράζ του Άρη;", "You again. What were you doing at Aris' garage?"}}, {0.6f, {Y, "Κοίτα τι έχει μέσα, και θα καταλάβεις.", "Look at what's inside, and you'll understand."}}};
        q.after.lines = {{D, "Ζεις; Ωραία. Άκου: ο Άρης έβαλε τιμή στο κεφάλι σου. Φύγε από την Αθήνα για λίγο.", "Alive? Good. Listen: Aris has put a price on your head. Leave Athens for a while."},
                         {S, "Στη Θεσσαλονίκη είναι ο Τάσος, ο νούμερο έξι. Το όνομά του είναι στο τετράδιο. Ξεκίνα από εκεί.", "In Thessaloniki there's Tasos, number six. His name is in the notebook. Start there."}};
    }

    // ---------------------------------------------------------------- 3. The north
    {
        StoryMission& q = add("thessaloniki", "Η πόλη που δεν βιάζεται", "The city that never hurries", "Τερμάτισε πρώτος", "Finish first", K::Race, -89801, -248597, -88670, -244883, 21.2f, kCloudy, 1800, 500);
        q.rivals = 4, q.skill = 0.42f, q.pace = 1.0f;
        q.before.actors = {{T, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.cars = {{"seat_leon_fr_2015", 4, 3.2f, 0.8f, 0}};
        q.before.lines = {{N, "Θεσσαλονίκη, παραλία. Πεντακόσια χιλιόμετρα από την Αθήνα.", "Thessaloniki, the sea front. Five hundred kilometres from Athens."},
                          {T, "Χαλαρά, αδερφέ. Εδώ δεν βιαζόμαστε. Εσύ είσαι του Νικήτα ο μικρός;", "Easy, brother. We're in no hurry here. You're Nikitas' little brother?"},
                          {Y, "Εγώ. Και στο τετράδιό του γράφει δίπλα στο όνομά σου πέντε χιλιάδες ευρώ.", "I am. And in his notebook it says five thousand euro beside your name."},
                          {T, "…Τρέξε πρώτα με τα παιδιά. Αν αξίζεις, θα τα πούμε.", "…Race my boys first. If you're worth it, we'll talk."}};
        q.radio = {{0.5f, {T, "Ωραία τα πας. Χαλαρά όμως, έχει ψιχάλα.", "Nicely done. But easy, the road is damp."}}};
        q.after.actors = {{T, 0.7f, 2.9f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{T, "Κερνάω μπουγάτσα. Και μετά, εσύ κι εγώ. Δεν μιλάω σε κανέναν που δεν με έχει νικήσει.", "Bougatsa is on me. And then, you and me. I don't talk to anybody who hasn't beaten me."}};
    }
    {
        StoryMission& q = add("tasos", "Χαλαρά", "Easy", "Νίκησε τον Τάσο", "Beat Tasos", K::Duel, -88670, -244883, -84900, -241900, 22.6f, kClear, 3000, 700);
        q.rival = T, q.rivalCar = "seat_leon_fr_2015", q.skill = 0.50f, q.pace = 0.98f;
        q.before.actors = {{T, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.cars = {{"seat_leon_fr_2015", 4, 3.2f, 0.5f, 0}};
        q.before.lines = {{T, "Έφαγες; Ήπιες; Πάμε τώρα να σε στείλω σπίτι σου.", "Have you eaten? Drunk something? Then let me send you home."}, {Y, "Χαλαρά, Τάσο.", "Easy, Tasos."}};
        q.radio = {{0.4f, {T, "Ρε συ, εσύ δεν βιάζεσαι. Εσύ πετάς!", "Man, you're not in a hurry. You fly!"}}};
        q.after.actors = {{T, 0.7f, 2.9f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{T, "Πήρα τα λεφτά, ναι. Για να αφήσω τον Άρη να κερδίσει έναν αγώνα. Ντρέπομαι ακόμα.", "I took the money, yes. To let Aris win a race. I'm still ashamed."},
                         {T, "Αλλά τα φρένα του Νικήτα… αυτό δεν το ήξερε κανείς μας. Ο αδερφός σου πέρασε από εδώ μετά το νοσοκομείο. Πήγαινε στα Μετέωρα.", "But Nikitas' brakes… none of us knew that. Your brother came through here after the hospital. He was going to Meteora."},
                         {Y, "Είναι ζωντανός!", "He's alive!"}};
    }
    {
        StoryMission& q = add("meteora", "Εκεί που τελειώνει ο δρόμος", "Where the road ends", "Ανέβα στο μοναστήρι πριν τη δύση", "Reach the monastery before sunset", K::Drive, -202661, -149827, -201500, -152000, 19.6f, kFair, 1500, 500);
        q.limit = 0.80f;
        q.before.actors = {{Y, 0.0f, 2.8f, 150}};
        q.before.lines = {{N, "Μετέωρα. Με τη δύση του ήλιου κλείνουν οι πόρτες.", "Meteora. At sunset the doors are closed."},
                          {Y, "Νικήτα, αν ήθελες να κρυφτείς από όλους, εδώ θα ερχόσουν.", "Nikitas, if you wanted to hide from everybody, this is where you'd come."}};
        q.radio = {{0.5f, {D, "Μίλησα με έναν γέρο φύλακα. Θυμάται έναν οδηγό που κούτσαινε. Βιάσου.", "I talked to an old guard. He remembers a driver with a limp. Hurry."}}};
        q.after.actors = {{Y, 0.0f, 2.8f, 150}};
        q.after.lines = {{N, "Ο φύλακας σου δίνει έναν φάκελο. Μέσα, ο γραφικός χαρακτήρας του Νικήτα.", "The guard gives you an envelope. Inside, Nikitas' handwriting."},
                         {B, "«Μικρέ, αν διαβάζεις αυτό, σταμάτα. Δεν φταίει ο Άρης για τα φρένα. Φταίει κάποιος που αγαπάμε. Άσε το.»", "“Kid, if you read this, stop. The brakes were not Aris' doing. It was somebody we love. Let it be.”"},
                         {Y, "Κάποιος που αγαπάμε;", "Somebody we love?"}};
    }
    {
        StoryMission& q = add("leonidas", "Ο κάμπος", "The plain", "Νίκησε τον Λεωνίδα", "Beat Leonidas", K::Duel, -135991, -138790, -139800, -141900, 14.5f, kClear, 4000, 800);
        q.rival = L, q.rivalCar = "audi_etron_55_2020", q.skill = 0.56f, q.pace = 0.96f;
        q.before.actors = {{L, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.cars = {{"audi_etron_55_2020", 1, 3.3f, 0.5f, 0}};
        q.before.lines = {{N, "Λάρισα. Σαράντα βαθμοί και καμία σκιά.", "Larissa. Forty degrees and no shade."},
                          {L, "Ο αδερφός σου μου χρωστάει μια ρεβάνς. Θα την πάρω από σένα.", "Your brother owes me a return match. I'll take it from you."},
                          {Y, "Αν κερδίσω, θα μου πεις ποιος μοίραζε τους φακέλους με τα λεφτά.", "If I win, you tell me who handed out the envelopes with the money."},
                          {L, "Αν κερδίσεις. Κάμπος. Ευθεία. Τα λέμε στο τέλος.", "If you win. The plain. A straight. See you at the end."}};
        q.radio = {{0.5f, {L, "Δεν ακούγεται τίποτα πίσω μου. Α, εσύ είσαι δίπλα.", "I hear nothing behind me. Ah, you're beside me."}}};
        q.after.actors = {{L, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{L, "Η Ρέα. Στη Μύκονο. Αυτή κρατάει τα βιβλία του Άρη. Εκείνη πληρώνει τους πάντες.", "Rea. On Mykonos. She keeps Aris' books. She pays everybody."},
                         {L, "Και, μικρέ… ο Νικήτας οδηγούσε καλύτερα από όλους μας. Πες του το, όταν τον βρεις.", "And, kid… Nikitas was better than all of us. Tell him, when you find him."}};
    }

    // ---------------------------------------------------------------- 4. The island
    {
        StoryMission& q = add("rea", "Άνεμος", "Wind", "Νίκησε τη Ρέα", "Beat Rea", K::Duel, 117689, 103525, 122500, 105400, 19.2f, kFair, 5000, 900);
        q.rival = R, q.rivalCar = "tesla_model_3_2021", q.skill = 0.60f, q.pace = 0.95f;
        q.before.actors = {{R, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.cars = {{"tesla_model_3_2021", 0, 3.3f, 0.5f, 0}};
        q.before.lines = {{N, "Μύκονος. Οκτώ μποφόρ και ένα άσπρο αυτοκίνητο που δεν κάνει θόρυβο.", "Mykonos. Eight Beaufort and a white car that makes no noise."},
                          {R, "Μου είπαν ότι έρχεσαι. Όλοι οι δρόμοι του Άρη περνάνε από μένα.", "They told me you were coming. All of Aris' roads pass through me."},
                          {Y, "Θέλω τα βιβλία. Ποιος πληρώθηκε εκείνη τη νύχτα;", "I want the books. Who was paid that night?"},
                          {R, "Κέρδισέ με μέχρι την Άνω Μερά και θα δεις ό,τι θέλεις. Χάσε, και φεύγεις κολυμπώντας.", "Beat me to Ano Mera and you'll see whatever you like. Lose, and you leave swimming."}};
        q.radio = {{0.45f, {R, "Δεν με άκουσες να έρχομαι, ε;", "You didn't hear me coming, did you?"}}, {0.75f, {S, "Μικρέ, άσε τα βιβλία. Γύρνα σπίτι. Αρκετά έμαθες.", "Kid, forget the books. Come home. You have learned enough."}}};
        q.after.actors = {{R, 0.8f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{R, "Κρατάω τον λόγο μου. Ο λογιστής φεύγει σε λίγο με τα βιβλία για το λιμάνι. Ακολούθησέ τον.", "I keep my word. The accountant leaves for the port with the books in a moment. Follow him."}};
    }
    {
        StoryMission& q = add("accountant", "Ο λογιστής", "The accountant", "Ακολούθησέ τον χωρίς να σε καταλάβει", "Follow him without being noticed", K::Tail, 121800, 105300, 117600, 104300, 20.9f, kFair, 2500, 600);
        q.rival = N, q.rivalCar = "audi_a2_2002", q.skill = 0.1f, q.limit = 15;
        q.before.lines = {{R, "Το ασημί Audi. Σταματάει πάντα στο παλιό λιμάνι για τσιγάρο. Τότε θα έχεις ένα λεπτό.", "The silver Audi. He always stops at the old port for a cigarette. Then you have one minute."}};
        q.radio = {{0.5f, {Y, "Αν το όνομα είναι εκεί μέσα, απόψε τελειώνει.", "If the name is in there, it ends tonight."}}};
        q.after.actors = {{Y, 0.1f, 2.7f, 170}};
        q.after.lines = {{N, "Σελίδα σαράντα δύο. Η νύχτα της Συγγρού. «Φρένα M3: 20.000 €. Παραλήπτης: Σ.»", "Page forty two. The night of Syngrou. “Brakes M3: 20,000 €. Paid to: S.”"},
                         {Y, "Σ. …Όχι. Δεν γίνεται.", "S. …No. It can't be."}};
    }
    {
        StoryMission& q = add("mykonos_night", "Χωρίς πλοίο", "No ship", "Χάσε την αστυνομία", "Lose the police", K::Escape, 117450, 104682, 0, 0, 21.4f, kFair, 1800, 600);
        q.heat = 2;
        q.before.lines = {{V, "Μικρέ, είμαι στη Μύκονο. Οι ντόπιοι περιπολικοί δουλεύουν για τον Άρη. Χάσε τους και μετά πάρε με τηλέφωνο.", "Kid, I'm on Mykonos. The local patrols work for Aris. Lose them and then call me."}};
        q.radio = {{0.4f, {V, "Δεν σε κυνηγάω εγώ απόψε. Εγώ θέλω τον Άρη.", "I'm not the one chasing you tonight. I want Aris."}}};
        q.after.lines = {{V, "Έχεις τα βιβλία, έτσι; Με αυτά τον κλείνω μέσα. Και θα καθαρίσει και το όνομα του Νικήτα.", "You have the books, don't you? With them I can lock him up. And Nikitas' name will be cleared."},
                         {Y, "Και εγώ;", "And me?"},
                         {V, "Εσύ θα τρέξεις ακόμα μία φορά. Με μένα, ή μόνος σου.", "You'll drive one more time. With me, or alone."}};
        q.choice = {"Θα εμπιστευτείς τη Βλάχου;", "Do you trust Vlachou?", "Ναι. Της στέλνω τις σελίδες", "Yes. I send her the pages", "Όχι. Αυτό είναι δικό μου", "No. This is mine", kTrustsPolice};
    }

    // ---------------------------------------------------------------- 5. The betrayal
    {
        StoryMission& q = add("rain", "Βροχή στον Πειραιά", "Rain in Piraeus", "Φτάσε στο συνεργείο πριν φύγει ο Στέλιος", "Reach the workshop before Stelios leaves", K::Drive, -31011, 50433, 0, 0, 23.2f, kRain, 800, 500);
        q.limit = 0.84f;
        q.before.actors = {{D, 0.7f, 2.9f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.lines = {{N, "Το πλοίο έδεσε στον Πειραιά μέσα στη βροχή.", "The ship came into Piraeus in the rain."},
                          {D, "Σε περίμενα. Τι έγινε; Είσαι άσπρος.", "I waited for you. What happened? You're white."},
                          {Y, "Σ. Ο Στέλιος πήρε τα λεφτά. Ο Στέλιος έκοψε τα φρένα.", "S. Stelios took the money. Stelios cut the brakes."},
                          {D, "…Όχι. Δεν ξέρεις τι λες. Ο Στέλιος είναι ο πατέρας μου.", "…No. You don't know what you're saying. Stelios is my father."}};
        q.radio = {{0.25f, {D, "Δεν το σηκώνει. Μαζεύει πράγματα, σίγουρα. Τρέχα!", "He doesn't answer. He's packing, I'm sure. Go!"}}, {0.7f, {Y, "Τρία χρόνια με κοίταζε στα μάτια.", "Three years he looked me in the eye."}}};
        q.after.actors = {{D, 0.7f, 2.9f, 10}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{N, "Τα φώτα αναμμένα, η πόρτα ανοιχτή. Στον πάγκο, ένα ζευγάρι κλειδιά και μια φωτογραφία του Νικήτα.", "The lights are on, the door is open. On the bench, a bunch of keys and a photo of Nikitas."},
                         {D, "Το Patrol! Φεύγει τώρα από την πίσω πόρτα!", "The Patrol! He's leaving by the back door right now!"}};
    }
    {
        StoryMission& q = add("stelios", "Μάστορα!", "Master!", "Πιάσε τον Στέλιο: μείνε κολλημένος πίσω του", "Catch Stelios: stay close behind him", K::Catch, -27906, 49904, -31800, 45700, 23.6f, kRain, 1000, 700);
        q.rival = S, q.rivalCar = "nissan_patrol_1995", q.skill = 0.25f, q.limit = 25;
        q.before.lines = {{Y, "Στέλιο! Σταμάτα!", "Stelios! Stop!"}, {S, "Συγγνώμη, μικρέ. Συγγνώμη…", "I'm sorry, kid. I'm sorry…"}};
        q.radio = {{0.3f, {D, "Μπαμπά, σταμάτα! Σε παρακαλώ!", "Dad, stop! Please!"}}};
        q.after.actors = {{S, 0.7f, 3.0f, 0}, {Y, -0.7f, 2.4f, 180}, {D, 1.7f, 3.5f, -30}};
        q.after.cars = {{"nissan_patrol_1995", 7, 0.6f, 9.5f, 12}};
        q.after.lines = {{S, "Ήρθαν στο συνεργείο με μια φωτογραφία της Ντίνας. «Ή τα φρένα, ή το κορίτσι», είπαν.", "They came to the workshop with a photo of Dina. “The brakes or the girl”, they said."},
                         {S, "Τα έκοψα μόνο τόσο ώστε να χάσει. Όχι να σκοτωθεί. Το ορκίζομαι.", "I cut them just enough for him to lose. Not to die. I swear."},
                         {D, "Γιατί δεν μου το είπες ποτέ;", "Why did you never tell me?"},
                         {S, "Τα λεφτά δεν τα άγγιξα. Τα έστελνα κάθε μήνα στον Νικήτα. Ξέρω πού είναι.", "I never touched the money. I sent it to Nikitas every month. I know where he is."}};
        q.choice = {"Τι θα κάνεις με τον Στέλιο;", "What will you do about Stelios?", "Τον συγχωρώ. Τον χρειάζομαι", "I forgive him. I need him", "Φύγε. Μη σε ξαναδώ", "Go. I never want to see you again", kSpared};
    }
    {
        StoryMission& q = add("raid", "Τρία περιπολικά", "Three patrol cars", "Χάσε την αστυνομία", "Lose the police", K::Escape, -26600, 52000, 0, 0, 23.9f, kDrizzle, 2200, 800);
        q.heat = 3;
        q.before.lines = {{D, "Ο Άρης έμαθε για τα βιβλία. Έστειλε τους πάντες εναντίον σου!", "Aris has heard about the books. He has sent everybody after you!"}};
        q.radio = {{0.3f, {A, "Μικρέ. Δώσε πίσω τα βιβλία και σου χαρίζω την M3. Σαν δώρο.", "Kid. Give back the books and the M3 is yours. As a present."}}, {0.5f, {Y, "Δεν τη θέλω για δώρο. Θα στην πάρω.", "I don't want it as a present. I'll take it from you."}}};
        q.after.lines = {{A, "Σάββατο, μεσάνυχτα. Συγγρού. Ό,τι έχω, για ό,τι έχεις.", "Saturday, midnight. Syngrou. All I have for all you have."},
                         {Y, "Θα είμαι εκεί. Αλλά πρώτα πρέπει να δω κάποιον.", "I'll be there. But first I have to see somebody."}};
    }
    {
        StoryMission& q = add("sounio", "Ο φύλακας του φάρου", "The keeper of the light", "Πήγαινε στο Σούνιο", "Go to Sounio", K::Drive, -1500, 81300, 1673, 81976, 6.6f, kClear, 1000, 900);
        q.before.actors = {{Y, 0.0f, 2.8f, 140}};
        q.before.lines = {{N, "Ξημερώνει. Ο Στέλιος έγραψε μόνο δύο λέξεις: «Σούνιο, ναός».", "Dawn. Stelios wrote only two words: “Sounio, temple”."}};
        q.radio = {{0.3f, {Y, "Τρία χρόνια έμενε μία ώρα από το σπίτι.", "For three years he lived one hour from home."}}, {0.75f, {D, "Μην τον μαλώσεις. Αγκάλιασέ τον πρώτα.", "Don't shout at him. Hug him first."}}};
        q.after.actors = {{B, 0.6f, 3.4f, 0}, {Y, -0.7f, 2.6f, 180}};
        q.after.lines = {{B, "Ακούω αυτή τη μηχανή από το Λαύριο. Αλλάζεις αργά τρίτη, μικρέ.", "I've been hearing this engine since Lavrio. You change into third too late, kid."},
                         {Y, "Νικήτα…", "Nikitas…"},
                         {B, "Το πόδι μου δεν πατάει πια γκάζι όπως παλιά. Έγινα φύλακας εδώ. Έχει ησυχία.", "My foot can't press an accelerator as it used to. I became a guard here. It's quiet."},
                         {Y, "Το Σάββατο τρέχω με τον Άρη. Έλα μαζί μου.", "On Saturday I race Aris. Come with me."},
                         {B, "Θα έρθω. Αλλά όχι έτσι όπως οδηγείς τώρα. Έχουμε δουλειά.", "I'll come. But not with the way you drive now. We have work to do."}};
    }

    // ---------------------------------------------------------------- 6. The king of Syngrou
    {
        StoryMission& q = add("lesson", "Το μάθημα", "The lesson", "Μάζεψε πόντους οδήγησης: ντριφτ, ξυστά περάσματα, ταχύτητα", "Collect driving points: drifts, near misses, speed", K::Skill, -7990, 75042, 0, 0, 17.2f, kClear, 1500, 800);
        q.limit = 240, q.points = 3500;
        q.before.actors = {{B, 0.7f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.lines = {{B, "Ο Άρης οδηγεί καθαρά. Σαν μηχανή. Εσύ πρέπει να οδηγήσεις σαν άνθρωπος: στα όρια.", "Aris drives cleanly. Like a machine. You must drive like a human being: on the limit."},
                          {B, "Δείξε μου. Γλίστρα το, πέρασε ξυστά, κράτα ταχύτητα. Μην το χτυπήσεις.", "Show me. Slide it, shave past them, keep up the speed. Don't hit anything."}};
        q.radio = {{0.25f, {B, "Κοίτα εκεί που θες να πας, όχι εκεί που πας.", "Look where you want to go, not where you're going."}}, {0.6f, {B, "Αυτό είναι. Τώρα σε αναγνωρίζω.", "That's it. Now I recognise you."}}};
        q.after.actors = {{B, 0.6f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.lines = {{B, "Είσαι καλύτερος από μένα. Μην το πεις πουθενά.", "You're better than me. Don't tell anybody."}};
    }
    {
        StoryMission& q = add("the_five", "Οι τελευταίοι πέντε", "The last five", "Τερμάτισε πρώτος", "Finish first", K::Race, -30691, 51042, -26600, 52000, 21.8f, kClear, 4000, 900);
        q.rivals = 5, q.skill = 0.60f, q.pace = 0.96f;
        q.before.actors = {{A, 0.9f, 3.2f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.before.cars = {{"audi_tt_2008", 1, 3.3f, 1.5f, 0}};
        q.before.lines = {{A, "Εγώ δεν τρέχω με όποιον κι όποιον. Πέντε δικοί μου σε περιμένουν. Πέρνα από πάνω τους.", "I don't race just anybody. Five of mine are waiting for you. Go through them."},
                          {Y, "Και μετά εσύ.", "And then you."},
                          {A, "Και μετά εγώ. Αν έχει μείνει κάτι από σένα.", "And then me. If there's anything left of you."}};
        q.radio = {{0.15f, {B, "Μην τους κυνηγάς όλους μαζί. Έναν έναν.", "Don't chase them all at once. One by one."}}, {0.7f, {B, "Τώρα άνοιξέ το.", "Now let it go."}}};
        q.after.lines = {{B, "Πέντε από πέντε. Απόψε κοιμήσου. Αύριο δεν θα κοιμηθεί κανείς.", "Five out of five. Sleep tonight. Tomorrow nobody will."}};
    }
    {
        StoryMission& q = add("king", "Ο βασιλιάς της Συγγρού", "The king of Syngrou", "Νίκησε τον Άρη", "Beat Aris", K::Duel, -27300, 52500, -23211, 46867, 0.1f, kClear, 10000, 1500);
        q.rival = A, q.rivalCar = "audi_tt_2008", q.skill = 0.70f, q.pace = 0.92f;
        q.before.actors = {{A, 0.8f, 3.1f, 0}, {Y, -0.7f, 2.5f, 180}, {B, -1.8f, 3.0f, 160}, {D, -2.6f, 2.3f, 150}};
        q.before.cars = {{"audi_tt_2008", 1, 3.3f, 0.5f, 0}};
        q.before.lines = {{N, "Σάββατο, μεσάνυχτα. Όλη η Αθήνα είναι στα μπαλκόνια.", "Saturday, midnight. All of Athens is on its balconies."},
                          {A, "Νικήτα. Νόμιζα ότι είχες πεθάνει.", "Nikitas. I thought you were dead."},
                          {B, "Λίγο. Μου πέρασε.", "A little. I got over it."},
                          {A, "Μικρέ, κανείς δεν με έχει νικήσει σε αυτόν τον δρόμο.", "Kid, nobody has ever beaten me on this road."},
                          {Y, "Κανείς που δεν πλήρωσες.", "Nobody you didn't pay."},
                          {A, "Η M3 στον τερματισμό. Όποιος φτάσει πρώτος, την παίρνει.", "The M3 stands at the finish. Whoever gets there first takes it."}};
        q.radio = {{0.08f, {B, "Άφησέ τον μπροστά στην αρχή. Κοίτα τι κάνει στα φρένα.", "Let him lead at first. Watch what he does on the brakes."}},
                   {0.45f, {A, "Τι έγινε, μικρέ; Κουράστηκες;", "What's wrong, kid? Tired?"}},
                   {0.60f, {B, "Τώρα. Φρένο αργά, γκάζι νωρίς. Όπως μικροί στην Αχαρνών.", "Now. Brake late, accelerate early. Like when we were kids in Acharnon Street."}},
                   {0.88f, {D, "Τον έχεις! ΤΟΝ ΕΧΕΙΣ!", "You've got him! YOU'VE GOT HIM!"}}};
        q.after.actors = {{A, 0.9f, 3.2f, 0}, {Y, -0.7f, 2.5f, 180}, {B, -1.8f, 3.0f, 160}};
        q.after.cars = {{"audi_tt_2008", 1, 3.3f, 5.5f, 20}, {"bmw_m3_e46_2003", 1, -3.6f, 9.0f, 155}};
        q.after.lines = {{A, "Αυτό… αυτό δεν μετράει. Τα βιβλία. Δώσε μου τα βιβλία!", "This… this doesn't count. The books. Give me the books!"},
                         {Y, "Έχασες, Άρη. Μπροστά σε όλους.", "You lost, Aris. In front of everybody."},
                         {B, "Μικρέ, μπαίνει στο αμάξι. Φεύγει!", "Kid, he's getting into the car. He's running!"}};
    }
    {
        StoryMission& q = add("the_fall", "Η πτώση", "The fall", "Πιάσε τον Άρη: μείνε κολλημένος πίσω του", "Catch Aris: stay close behind him", K::Catch, -23454, 47389, -26900, 52200, 0.6f, kClear, 3000, 1200);
        q.rival = A, q.rivalCar = "audi_tt_2008", q.skill = 0.42f, q.limit = 36;
        q.before.lines = {{B, "Αν φτάσει στη θάλασσα, τον χάσαμε. Έχει σκάφος. Κόλλα του!", "If he reaches the sea, we lose him. He has a boat. Stick to him!"}};
        q.radio = {{0.4f, {A, "Τι θέλεις; Λεφτά; Πες μου πόσα!", "What do you want? Money? Tell me how much!"}}, {0.55f, {Y, "Θέλω να πεις τι έκανες. Σε όλους.", "I want you to say what you did. To everybody."}}};
        q.after.actors = {{A, 0.7f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}};
        q.after.cars = {{"audi_tt_2008", 1, 0.8f, 9.0f, 35}};
        q.after.lines = {{A, "Εντάξει… εντάξει. Εγώ πλήρωσα για τα φρένα. Εγώ. Σταμάτα.", "All right… all right. I paid for the brakes. Me. Stop."},
                         {Y, "Το άκουσε όλη η Συγγρού. Το τηλέφωνο είναι ανοιχτό.", "All of Syngrou heard it. The phone is on."},
                         {A, "Θα το μετανιώσεις.", "You'll regret this."}};
        q.choice = {"Τα κλειδιά της M3 είναι στο χέρι σου. Πώς τελειώνει αυτό;", "The keys of the M3 are in your hand. How does this end?", "Με δικαιοσύνη: δίνω τα πάντα στη Βλάχου", "With justice: I give everything to Vlachou", "Με το στέμμα: η Συγγρού είναι δική μου",
                    "With the crown: Syngrou is mine", kJustice};
    }
    {
        StoryMission& q = add("m3", "Το αμάξι του Νικήτα", "Nikitas' car", "Βγάλε την M3 από την Αθήνα: χάσε την αστυνομία", "Get the M3 out of Athens: lose the police", K::Escape, -23211, 46867, 0, 0, 1.2f, kClear, 6000, 2000);
        q.heat = 3, q.loan = "bmw_m3_e46_2003";
        q.before.actors = {{B, 0.6f, 2.9f, 0}, {Y, -0.7f, 2.4f, 180}};
        q.before.lines = {{B, "Τρία χρόνια δεν την άκουσα. Βάλε μπρος.", "I haven't heard her for three years. Start her up."},
                          {Y, "Εσύ πρέπει να την οδηγήσεις.", "You should be the one driving."},
                          {B, "Όχι. Τώρα είναι δική σου. Και… μικρέ; Οι μισοί αστυνομικοί της πόλης δουλεύουν ακόμα για τον Άρη. Μην τη γρατζουνίσεις.", "No. She's yours now. And… kid? Half the police of this town still work for Aris. Don't scratch her."}};
        q.radio = {{0.2f, {V, "Κρατήσου λίγο. Μαζεύω τους δικούς μου ανθρώπους.", "Hold on. I'm gathering my own people."}}, {0.5f, {B, "Άκου πώς τραγουδάει!", "Listen to her sing!"}}};
    }
    return m;
}
} // namespace

const Person_& storyPerson(Who w) {
    static const Person_ list[size_t(Who::Count)] = {
        {"", "", "", "", "man", {1, 1, 1}, 0xC9D3DE},
        {"Εσύ", "You", "Ο μικρός αδερφός", "The little brother", "man", {1, 1, 1}, 0x59B8FF},
        {"Στέλιος", "Stelios", "Ο μάστορας", "The mechanic", "master", {1, 1, 1}, 0xFFB65C},
        {"Ντίνα", "Dina", "Νούμερο οκτώ", "Number eight", "woman", {1, 1, 1}, 0xFF7FB0},
        {"Άρης", "Aris", "Ο βασιλιάς της Συγγρού", "The king of Syngrou", "dealer", {1, 1, 1}, 0xFF5B52},
        {"Βλάχου", "Vlachou", "Υπαστυνόμος", "Police lieutenant", "saleswoman", {0.55f, 0.65f, 1.0f}, 0x8FA8FF},
        {"Νικήτας", "Nikitas", "Ο αδερφός σου", "Your brother", "brother", {1, 1, 1}, 0x7FE3B0},
        {"Τάσος", "Tasos", "Νούμερο έξι, Θεσσαλονίκη", "Number six, Thessaloniki", "tasos", {1, 1, 1}, 0xE8D27A},
        {"Λεωνίδας", "Leonidas", "Νούμερο τρία, Λάρισα", "Number three, Larissa", "leonidas", {1, 1, 1}, 0xD9B48A},
        {"Ρέα", "Rea", "Νούμερο δύο, Μύκονος", "Number two, Mykonos", "rea", {1, 1, 1}, 0xC7F0FF},
    };
    return list[size_t(w)];
}

const std::vector<StoryMission>& storyMissions() {
    static const std::vector<StoryMission> list = make();
    return list;
}
const std::vector<StoryChapter>& storyChapters() {
    static const std::vector<StoryChapter> list = {{"Η επιστροφή", "The return", 0}, {"Η Ντίνα", "Dina", 4}, {"Ο βορράς", "The north", 8}, {"Το νησί", "The island", 12}, {"Η προδοσία", "The betrayal", 15}, {"Ο βασιλιάς της Συγγρού", "The king of Syngrou", 19}};
    return list;
}
int storyChapterOf(int mission) {
    int c = 0;
    for (size_t i = 0; i < storyChapters().size(); i++)
        if (mission >= storyChapters()[i].first) c = int(i);
    return c;
}

const StoryScene& storyEnding(int flags) {
    static const std::array<StoryScene, 4> list = [] {
        std::vector<StoryScene> e(4);
        for (int k = 0; k < 4; k++) {
            const bool justice = k & 1, spared = k & 2;
            StoryScene& s = e[size_t(k)];
            s.actors = {{B, 0.7f, 3.0f, 0}, {Y, -0.7f, 2.5f, 180}, {D, -1.9f, 3.1f, 165}};
            if (spared) s.actors.push_back({S, 1.9f, 3.4f, -20});
            s.lines = {{N, "Σούνιο. Ο ήλιος ανεβαίνει πίσω από τα νησιά.", "Sounio. The sun rises behind the islands."}};
            if (justice) {
                s.lines.push_back({V, "Ο Άρης υπέγραψε τα πάντα. Οι Οκτώ διαλύθηκαν. Και ο φάκελος του Νικήτα έκλεισε: ατύχημα δεν ήταν.", "Aris has signed everything. The Eight are finished. And Nikitas' file is closed: it was no accident."});
                s.lines.push_back({Y, "Και οι δρόμοι;", "And the streets?"});
                s.lines.push_back({V, "Οι δρόμοι είναι για όλους. Αν σε ξαναδώ με διακόσια… θα κάνω πως δεν είδα. Μία φορά.", "The streets are for everybody. If I see you at two hundred again… I'll pretend I didn't. Once."});
            } else {
                s.lines.push_back({D, "Οι Οκτώ δεν υπάρχουν πια. Όλοι ρωτάνε ένα πράγμα: ποιος είναι ο νέος βασιλιάς.", "The Eight are gone. Everybody asks one thing: who is the new king."});
                s.lines.push_back({Y, "Δεν θέλω θρόνο. Θέλω καθαρούς αγώνες. Χωρίς φακέλους, χωρίς κομμένα φρένα.", "I don't want a throne. I want clean races. No envelopes, no cut brakes."});
                s.lines.push_back({B, "Ένας βασιλιάς που δεν θέλει θρόνο. Η Συγγρού σε περίμενε καιρό.", "A king who wants no throne. Syngrou has waited for you a long time."});
            }
            if (spared) {
                s.lines.push_back({S, "Νικήτα… δεν ξέρω πώς να ζητήσω συγγνώμη.", "Nikitas… I don't know how to say I'm sorry."});
                s.lines.push_back({B, "Ξέρεις. Φτιάξε της τα φρένα. Σωστά αυτή τη φορά.", "Yes you do. Mend her brakes. Properly this time."});
            } else {
                s.lines.push_back({D, "Ο πατέρας μου έφυγε από την Αθήνα. Μου άφησε το συνεργείο. Ίσως μια μέρα…", "My father has left Athens. He left me the workshop. Perhaps one day…"});
                s.lines.push_back({B, "Μια μέρα θα πάω εγώ να τον βρω.", "One day I'll go and find him."});
            }
            s.lines.push_back({B, "Λοιπόν, μικρέ. Η Ελλάδα έχει εκατό χιλιάδες χιλιόμετρα δρόμο. Πού πάμε;", "Well, kid. Greece has a hundred thousand kilometres of road. Where do we go?"});
            s.lines.push_back({Y, "Όπου μας βγάλει.", "Wherever it takes us."});
            s.lines.push_back({N, "ΝΥΧΤΕΣ ΑΣΦΑΛΤΟΥ. Τέλος.", "NIGHTS OF ASPHALT. The end."});
        }
        return std::array<StoryScene, 4>{e[0], e[1], e[2], e[3]};
    }();
    return list[size_t((flags & kJustice ? 1 : 0) | (flags & kSpared ? 2 : 0))];
}

void StoryProgress::load(const Ini& f) {
    begin();
    m_next = std::clamp(f.integer("story", "next", 0), 0, int(storyMissions().size()));
    m_flags = f.integer("story", "flags", 0) & 7;
    fails = std::clamp(f.integer("story", "fails", 0), 0, 100);
    ended = f.flag("story", "ended", false);
}
void StoryProgress::save(Ini& f) const {
    if (!m_next && !m_flags && !fails) return;
    f.set("story", "next", m_next), f.set("story", "flags", m_flags), f.set("story", "fails", fails), f.set("story", "ended", ended);
}

const char* storyVoice(Who w) {
    static const char* const names[] = {"narrator", "you", "stelios", "dina", "aris", "vlachou", "nikitas", "tasos", "leonidas", "rea"};
    static_assert(std::size(names) == size_t(Who::Count));
    return names[size_t(w)];
}

std::vector<StoryLine> storyLines() {
    std::vector<StoryLine> all;
    auto add = [&](const StoryLine& l) {
        if (std::none_of(all.begin(), all.end(), [&](const StoryLine& o) { return o.who == l.who && std::string(o.greek) == l.greek && std::string(o.english) == l.english; })) all.push_back(l);
    };
    for (const StoryMission& m : storyMissions()) {
        for (const StoryLine& l : m.before.lines) add(l);
        for (const StoryRadio& r : m.radio) add(r.line);
        for (const StoryLine& l : m.after.lines) add(l);
    }
    for (int f = 0; f < 8; f++)
        for (const StoryLine& l : storyEnding(f).lines) add(l);
    return all;
}

} // namespace gcs
