#include "people/Talk.h"

namespace gcs {

const std::vector<TalkLine>& talkLines() {
    using M = Moment;
    static const std::vector<TalkLine> lines = {
        // The woman at the counter of the workshop
        {"woman", M::Morning, "Καλημέρα! Πρωί πρωί ήρθες, ωραία.", "Good morning! Up early, I like that."},
        {"woman", M::Morning, "Καλημέρα! Έχω φρέσκο καφέ, και τα παιδιά έχουν όρεξη για δουλειά.", "Good morning! The coffee is fresh and the boys are in the mood for work."},
        {"woman", M::Welcome, "Γεια σου! Τι θα κάνουμε σήμερα στο αμάξι;", "Hi there! What are we doing to the car today?"},
        {"woman", M::Welcome, "Καλώς ήρθες! Πες μου, επισκευή ή βελτίωση;", "Welcome! Tell me, a repair or an upgrade?"},
        {"woman", M::Welcome, "Γεια! Σε άκουσα από τον δρόμο. Ωραίος ήχος.", "Hi! I heard you from the street. Nice sound."},
        {"woman", M::Evening, "Καλησπέρα! Ό,τι θες, εδώ είμαστε.", "Good evening! Whatever you need, we're here."},
        {"woman", M::Evening, "Καλησπέρα! Βραδινή βόλτα, ε; Πες μου τι χρειάζεσαι.", "Good evening! A night drive, huh? Tell me what you need."},
        {"woman", M::Idle, "Με την ησυχία σου. Εγώ δεν βιάζομαι.", "Take your time. I'm in no hurry."},
        {"woman", M::Idle, "Αν θες πιο πολλά άλογα, ξεκίνα από τα φρένα. Σοβαρά μιλάω.", "If you want more power, start with the brakes. I'm serious."},
        {"woman", M::Idle, "Χθες μας έφεραν ένα με λάστιχα σαν καθρέφτη. Εσύ τα κοιτάς τα δικά σου;", "Yesterday somebody came in with tyres like mirrors. Do you check yours?"},
        {"woman", M::NoCar, "Φέρε μέσα το αμάξι και τα λέμε.", "Bring the car inside and we'll talk."},
        {"woman", M::NoCar, "Το αμάξι πού είναι; Χωρίς αυτό δεν κάνουμε δουλειά!", "Where's the car? We can't do much without it!"},
        {"woman", M::Repair, "Μην ανησυχείς, θα γίνει σαν καινούργιο.", "Don't worry, it'll be as good as new."},
        {"woman", M::Repair, "Ωχ, πώς το έκανες έτσι; Τέλος πάντων, το αναλαμβάνουμε.", "Ouch, how did you do that? Never mind, we'll take care of it."},
        {"woman", M::Parts, "Ωραία επιλογή! Τα παιδιά το σηκώνουν τώρα.", "Good choice! The boys are lifting it now."},
        {"woman", M::Parts, "Θα γίνει άλλο αμάξι, θα δεις.", "It'll be a different car, you'll see."},
        {"woman", M::Bye, "Γεια σου! Και φόρα τη ζώνη σου.", "Bye! And wear your seat belt."},
        {"woman", M::Bye, "Καλό δρόμο! Και πρόσεχε.", "Have a good drive! And take care."},
        // The mechanic, who also works at the petrol stations
        {"mechanic", M::Morning, "Καλημέρα, αφεντικό!", "Morning, boss!"},
        {"mechanic", M::Welcome, "Γεια σου, φίλε! Μη σου δίνω το χέρι, είναι γεμάτο λάδια.", "Hey, my friend! I won't shake hands, mine are covered in oil."},
        {"mechanic", M::Welcome, "Γεια σου! Κάτσε να τελειώσω αυτή τη βίδα.", "Hey! Let me just finish this bolt."},
        {"mechanic", M::Welcome, "Καλώς τον άνθρωπο με το γερό γκάζι!", "Here comes the one with the heavy right foot!"},
        {"mechanic", M::Evening, "Καλησπέρα! Ακόμα εδώ είμαι, εγώ κοιμάμαι κάτω από τα αμάξια.", "Evening! Still here, I sleep under the cars."},
        {"mechanic", M::Idle, "Άκου τη μηχανή σου. Όταν κάτι δεν πάει καλά, στο λέει.", "Listen to your engine. When something is wrong, it tells you."},
        {"mechanic", M::Idle, "Πού είναι το δεκάρι κλειδί; Πάντα το δεκάρι χάνεται.", "Where's the ten millimetre spanner? It's always the ten that goes missing."},
        {"mechanic", M::Idle, "Κρύα μηχανή δεν την πατάς. Άσ' την πρώτα να ζεσταθεί.", "Never push a cold engine. Let it warm up first."},
        {"mechanic", M::Repair, "Το παίρνω εγώ. Σε λίγο είναι έτοιμο.", "I'll take it. It'll be ready soon."},
        {"mechanic", M::Parts, "Ήρθε η ώρα της χαράς! Το σηκώνω.", "Now comes the fun part! I'm lifting it."},
        {"mechanic", M::Done, "Έτοιμο! Πάρ' το και πες μου πώς πάει.", "Done! Take it and tell me how it drives."},
        {"mechanic", M::Done, "Τέλος! Σφίχτηκαν όλα, δύο φορές.", "Finished! Everything is tight, I checked twice."},
        {"mechanic", M::Bye, "Άντε, καλούς δρόμους!", "Off you go, have a good one!"},
        {"mechanic", M::Fill, "Αμέσως! Το γεμίζω μέχρι πάνω.", "Right away! Up to the brim."},
        {"mechanic", M::Fill, "Σβήσε τη μηχανή και άσ' το πάνω μου.", "Switch the engine off and leave it to me."},
        {"mechanic", M::Filled, "Έτοιμος! Καλό ταξίδι.", "All done! Have a good trip."},
        {"mechanic", M::Filled, "Γέμισε. Κοίτα και τα λάστιχα πριν βγεις στην εθνική.", "It's full. Check the tyres before you get on the motorway."},
        // The dealer's
        {"saleswoman", M::Morning, "Καλημέρα σας! Ελάτε, ρίξτε μια ματιά.", "Good morning! Come in, have a look around."},
        {"saleswoman", M::Welcome, "Καλώς ήρθατε! Ψάχνετε κάτι συγκεκριμένο;", "Welcome! Are you looking for something special?"},
        {"saleswoman", M::Welcome, "Γεια σας! Αν θέλετε, σας δείχνω όλα τα αυτοκίνητα.", "Hello! If you like, I'll show you all the cars."},
        {"saleswoman", M::Evening, "Καλησπέρα σας! Με τα φώτα αναμμένα είναι ακόμα πιο όμορφα.", "Good evening! With the lights on they look even better."},
        {"saleswoman", M::Idle, "Μπορείτε να ανοίξετε τις πόρτες και να καθίσετε μέσα.", "You may open the doors and sit inside."},
        {"saleswoman", M::Idle, "Παίρνουμε και το παλιό σας, αν θέλετε.", "We also buy your old one, if you like."},
        {"saleswoman", M::Bought, "Με γεια το αυτοκίνητο! Καλορίζικο!", "Congratulations on the new car! May it bring you luck!"},
        {"saleswoman", M::Bye, "Ευχαριστούμε! Να μας ξανάρθετε.", "Thank you! Come and see us again."},
        {"dealer", M::Morning, "Καλημέρα! Ό,τι ώρα πρέπει ήρθατε.", "Good morning! You came at just the right time."},
        {"dealer", M::Welcome, "Γεια σας! Αυτά εδώ είναι τα καλύτερά μας.", "Hello! These here are our best ones."},
        {"dealer", M::Evening, "Καλησπέρα! Για εσάς μένουμε ανοιχτά.", "Good evening! For you we stay open."},
        {"dealer", M::Offer, "Έχετε καλό μάτι. Αυτό φεύγει γρήγορα.", "You have a good eye. This one won't be here for long."},
        {"dealer", M::Offer, "Καθίστε στο τιμόνι και θα το αγαπήσετε αμέσως.", "Sit behind the wheel and you'll love it at once."},
        {"dealer", M::Offer, "Ένας οδηγός, πάντα σε γκαράζ. Σαν να βγήκε χθες από το εργοστάσιο.", "One owner, always kept in a garage. As if it left the factory yesterday."},
        {"dealer", M::Idle, "Για την τιμή, κάτι θα κάνουμε. Μιλήστε μου.", "We can do something about the price. Talk to me."},
        {"dealer", M::Bought, "Συγχαρητήρια! Διαλέξατε σωστά.", "Congratulations! You chose well."},
        {"dealer", M::Bye, "Στο καλό! Και μην το σκέφτεστε πολύ.", "Goodbye! And don't think about it for too long."},
        // Passengers
        {"passenger", M::GetIn, "Γεια σου! Πάμε, και βάλε λίγη μουσική αν θες.", "Hi! Let's go, and put some music on if you like."},
        {"passenger", M::GetIn, "Γεια σου! Ευτυχώς που ήρθες, είχα αρχίσει να ανησυχώ.", "Hello! Good thing you came, I was starting to worry."},
        {"passenger", M::Fast, "Πιο σιγά, σε παρακαλώ! Θέλω να φτάσω ολόκληρη!", "Slower, please! I want to arrive in one piece!"},
        {"passenger", M::Fast, "Εντάξει, βιάζομαι. Αλλά όχι τόσο πολύ!", "All right, I am in a hurry. But not that much!"},
        {"passenger", M::Bang, "Παναγία μου! Τον δρόμο κοίτα!", "Good heavens! Watch the road!"},
        {"passenger", M::Bang, "Ωχ! Είσαι καλά; Πάμε πιο προσεκτικά.", "Ouch! Are you all right? Let's be more careful."},
        {"passenger", M::Arrived, "Εδώ είμαστε! Ευχαριστώ πολύ, να είσαι καλά.", "Here we are! Thank you very much, take care."},
        {"passenger", M::Arrived, "Τέλεια, φτάσαμε. Κράτα τα ρέστα!", "Perfect, we're here. Keep the change!"},
        {"passenger2", M::GetIn, "Χαίρετε! Πάμε, και δεν βιαζόμαστε.", "Good day, driver. Let's go, there's no rush."},
        {"passenger2", M::GetIn, "Γεια σου! Να βάλω τη ζώνη μου και φύγαμε.", "Hello! Let me put my belt on and off we go."},
        {"passenger2", M::Fast, "Ε, ε! Δεν είμαστε σε ράλι!", "Hey, hey! This isn't a rally!"},
        {"passenger2", M::Fast, "Σιγά, άνθρωπέ μου! Έχω παιδιά που με περιμένουν!", "Slow down, man! I have children waiting for me!"},
        {"passenger2", M::Bang, "Τι κάνεις εκεί; Θα μας σκοτώσεις!", "What are you doing? You'll get us killed!"},
        {"passenger2", M::Bang, "Ωραία τα κατάφερες. Ποιος θα το πληρώσει αυτό;", "Well done. Who's going to pay for that?"},
        {"passenger2", M::Arrived, "Μπράβο, καλός οδηγός είσαι. Γεια σου!", "Well done, you're a good driver. Goodbye!"},
        {"passenger2", M::Arrived, "Φτάσαμε κιόλας; Ευχαριστώ πολύ!", "Here already? Thanks a lot!"},
        // Other drivers
        {"driver1", M::Crashed, "Πού πας, ρε φίλε; Κοίτα μπροστά σου!", "Where are you going, man? Look ahead!"},
        {"driver1", M::Crashed, "Το αμάξι μου! Χθες το έπλυνα!", "My car! I washed it yesterday!"},
        {"driver1", M::Calm, "Άσ' το, λαμαρίνα είναι. Να προσέχεις όμως.", "Forget it, it's only sheet metal. But be careful."},
        {"driver1", M::Waiting, "Άντε, φίλε, θα πάμε καμιά ώρα;", "Come on, my friend, are we going today?"},
        {"driver2", M::Crashed, "Κοίτα τι έκανες! Ποιος θα το πληρώσει αυτό;", "Look what you did! Who's going to pay for this?"},
        {"driver2", M::Crashed, "Τώρα πώς θα πάω στη δουλειά, μου λες;", "Now how do I get to work, tell me?"},
        {"driver2", M::Calm, "Τέλος πάντων. Βιάζομαι, φεύγω.", "Never mind. I'm in a hurry, I'm off."},
        {"driver2", M::Waiting, "Έλα, προχώρα! Έχει κόσμο πίσω σου!", "Come on, move! There are people behind you!"},
        {"driver3", M::Crashed, "Παναγία μου, με τρόμαξες! Τρέχεις σαν τρελός!", "Good heavens, you scared me! You drive like a madman!"},
        {"driver3", M::Crashed, "Δεν με είδες; Τόσο μεγάλο αμάξι!", "Didn't you see me? Such a big car!"},
        {"driver3", M::Calm, "Εντάξει, δεν χτύπησα. Εσύ είσαι καλά;", "It's all right, I'm not hurt. Are you okay?"},
        {"driver3", M::Waiting, "Συγγνώμη, θα περάσουμε;", "Excuse me, may we pass?"},
        // On the pavement
        {"walker1", M::Hello, "Γεια σου!", "Hello!"},
        {"walker1", M::Scared, "Ε! Σιγά, ρε φίλε!", "Hey! Easy, man!"},
        {"walker1", M::Admires, "Πω πω, τι αμάξι είναι αυτό!", "Wow, what a car!"},
        {"walker1", M::Chat, "Και του λέω, άσε με να οδηγήσω εγώ. Και στην πρώτη στροφή μού σβήνει!", "And I tell him, let me drive. And in the first bend it stalls!"},
        {"walker1", M::Answer, "Σοβαρά; Και μετά τι έκανες;", "Seriously? And then what did you do?"},
        {"walker1", M::Phone, "Ναι, έρχομαι, έρχομαι. Σε πέντε λεπτά είμαι εκεί.", "Yes, I'm coming, I'm coming. I'll be there in five minutes."},
        {"walker1", M::Phone, "Έλα, δεν σ' ακούω καλά. Λέγε!", "Hello, I can't hear you well. Go on!"},
        {"walker1", M::Chat, "Τελικά το πήρα το αμάξι. Μεταχειρισμένο, αλλά πετάει!", "I bought the car after all. Used, but it flies!"},
        {"walker1", M::Answer, "Έλα τώρα, πλάκα μου κάνεις!", "Come on, you're kidding me!"},
        {"walker2", M::Phone, "Όχι, ρε, σου λέω την αλήθεια. Τον είδα με τα μάτια μου!", "No, man, I'm telling you the truth. I saw him with my own eyes!"},
        {"walker2", M::Phone, "Ναι, μάνα, έφαγα. Ναι, σου λέω, έφαγα!", "Yes, mum, I have eaten. Yes, I'm telling you, I have eaten!"},
        {"walker2", M::Chat, "Δύο ώρες έψαχνα να παρκάρω. Δύο ώρες!", "Two hours I looked for a parking space. Two hours!"},
        {"walker2", M::Answer, "Α, καλά! Αυτό δεν γίνεται!", "Oh, come on! That can't be true!"},
        {"walker3", M::Phone, "Έλα, μωρό μου. Ναι, τώρα βγήκα από τη δουλειά.", "Hi, sweetheart. Yes, I just left work."},
        {"walker3", M::Phone, "Τι λες τώρα; Και εκείνη τι του είπε;", "You don't say! And what did she tell him?"},
        {"walker3", M::Chat, "Και γυρνάω, και τον βλέπω μπροστά μου. Πάγωσα!", "And I turn round, and there he is in front of me. I froze!"},
        {"walker3", M::Answer, "Αποκλείεται! Πες μου ότι λες ψέματα!", "No way! Tell me you're making this up!"},
        {"walker4", M::Phone, "Ωραία, τα λέμε το βράδυ. Φιλάκια, γεια!", "Great, talk to you tonight. Kisses, bye!"},
        {"walker4", M::Phone, "Μα πού είσαι; Σε περιμένω μισή ώρα εδώ!", "But where are you? I've been waiting here for half an hour!"},
        {"walker4", M::Chat, "Το είδες το καινούριο μαγαζί στη γωνία; Τέλειο είναι!", "Have you seen the new shop at the corner? It's perfect!"},
        {"walker4", M::Answer, "Χα, το ήξερα! Σου το είχα πει!", "Ha, I knew it! I told you so!"},
        {"walker2", M::Hello, "Γεια σας, τι κάνετε;", "Hello, how are you?"},
        {"walker2", M::Scared, "Τι κάνεις εκεί; Έχει κόσμο εδώ!", "What are you doing? There are people here!"},
        {"walker2", M::Admires, "Ωραίο αμάξι. Πόσα άλογα βγάζει;", "Nice car. How much power does it have?"},
        {"walker2", M::Chat, "Το βράδυ έχει μπάλα. Έρχεσαι από το σπίτι;", "There's football tonight. Are you coming over?"},
        {"walker2", M::Answer, "Έρχομαι, αλλά φέρνω εγώ τα σουβλάκια.", "I'm coming, but I'll bring the souvlaki."},
        {"walker3", M::Hello, "Γεια! Καλή σου μέρα!", "Hi! Have a nice day!"},
        {"walker3", M::Scared, "Πρόσεχε! Παραλίγο να με χτυπήσεις!", "Watch out! You nearly hit me!"},
        {"walker3", M::Admires, "Κοίτα ένα ωραίο αμάξι!", "Look, what a pretty car!"},
        {"walker3", M::Chat, "Πάμε για καφέ στην πλατεία; Έχει ωραία μέρα.", "Shall we have a coffee at the square? It's a lovely day."},
        {"walker3", M::Answer, "Πάμε, αλλά σήμερα κερνάς εσύ!", "Let's go, but today it's on you!"},
        {"walker4", M::Hello, "Γεια σου, καλή βόλτα!", "Hello, have a nice trip!"},
        {"walker4", M::Scared, "Ε! Εδώ είναι πεζοδρόμιο!", "Hey! This is the pavement!"},
        {"walker4", M::Admires, "Αυτό το χρώμα μού αρέσει πολύ!", "I really like that colour!"},
        {"walker4", M::Chat, "Χθες πήγαμε για μπάνιο. Το νερό ήταν υπέροχο.", "Yesterday we went swimming. The water was wonderful."},
        {"walker4", M::Answer, "Αλήθεια; Την επόμενη φορά έρχομαι κι εγώ.", "Really? Next time I'm coming too."},
        // Police, over the loudspeaker
        {"police", M::Halt, "Αστυνομία! Σταμάτα στην άκρη του δρόμου!", "Police! Pull over to the side of the road!"},
        {"police", M::Halt, "Εσύ με το αυτοκίνητο μπροστά! Σταμάτα αμέσως!", "You in the car ahead! Stop immediately!"},
        {"police", M::More, "Σταμάτα το όχημα! Δεν έχεις πού να πας!", "Stop the vehicle! You have nowhere to go!"},
        {"police", M::More, "Τελευταία προειδοποίηση! Σβήσε τη μηχανή!", "Final warning! Switch off the engine!"},
        {"police", M::Caught, "Τέλος διαδρομής. Σβήσε τη μηχανή, και τα χέρια στο τιμόνι.", "End of the road. Switch off the engine, hands on the wheel."},
        {"police", M::Caught, "Δίπλωμα και άδεια κυκλοφορίας, παρακαλώ.", "Driving licence and registration, please."},
        {"police", M::Lost, "Κέντρο, τον χάσαμε. Επαναλαμβάνω, τον χάσαμε.", "Control, we've lost him. I repeat, we've lost him."},
        // Rivals in races
        {"rival", M::Challenge, "Ελπίζω να έφερες και δεύτερη μηχανή. Θα τη χρειαστείς.", "I hope you brought a second engine. You'll need it."},
        {"rival", M::Challenge, "Κοίτα καλά τα πίσω μου φώτα. Αυτά θα βλέπεις σε όλο τον αγώνα.", "Take a good look at my tail lights. You'll see them for the whole race."},
        {"rival", M::Beaten, "Μπράβο. Σήμερα ήσουν καλύτερος.", "Well done. You were the better one today."},
        {"rival", M::Beaten, "Τύχη! Θέλω ρεβάνς!", "Luck! I want a rematch!"},
        {"rival", M::Winner, "Μη στεναχωριέσαι. Κάποιος πρέπει να βγαίνει και δεύτερος.", "Don't be sad. Somebody has to come second."},
        {"rival2", M::Challenge, "Εμένα δεν με έχει περάσει κανείς αυτή την εβδομάδα. Να δούμε.", "Nobody has passed me this week. Let's see."},
        {"rival2", M::Challenge, "Πάμε καθαρά, χωρίς χτυπήματα. Εντάξει;", "Let's keep it clean, no contact. All right?"},
        {"rival2", M::Beaten, "Τι ήταν αυτό στη στροφή; Θέλω να μου το μάθεις!", "What was that in the corner? You have to teach me!"},
        {"rival2", M::Winner, "Ωραίος αγώνας! Την άλλη φορά φρέναρε πιο αργά.", "Nice race! Next time, brake later."},
    };
    return lines;
}

const TalkLine* TalkPicker::pick(const std::string& who, Moment m) {
    const auto& all = talkLines();
    m_said.resize(all.size(), 0);
    std::vector<int> can;
    int oldest = INT32_MAX;
    for (size_t i = 0; i < all.size(); i++)
        if (all[i].moment == m && who == all[i].who) oldest = std::min(oldest, m_said[i]);
    for (size_t i = 0; i < all.size(); i++)
        if (all[i].moment == m && who == all[i].who && m_said[i] == oldest) can.push_back(int(i));
    if (can.empty()) return nullptr;
    const int k = can[size_t(m_random.unit() * float(can.size())) % can.size()];
    m_said[size_t(k)] = ++m_count;
    return &all[size_t(k)];
}

} // namespace gcs
