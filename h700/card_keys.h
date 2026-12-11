/* Each shoulder declared as a layer can override selected physical buttons.
 * Build the sixteen shoulder combinations once, when the card is opened. */
static const char *const pad_names[]={"B","Y","Select","Start","Up","Down","Left","Right","A","X","L1","R1","L2","R2"};
static const char *const cell_names[]={"up","down","left","right","a","b","x","y","l","r","select","start",
    "0","1","2","3","4","5","6","7","8","9","star","hash","lsoft","rsoft","clear"};
enum { PAD_SELECT=2, PAD_START=3, NOKIA_LEFT_SOFT=24, NOKIA_RIGHT_SOFT=25 };
static struct {
    uint32_t alternate[4][14], map[16][14];
    unsigned seen, shifted[4], layer_mask, chord_mask;
    char labels[14][96];
    bool use_defaults;
    uint16_t previous_pad, pending_taps, blocked_directions;
} card_keys;

static unsigned pad_index(const char *name) {
    unsigned i=0;
    while (i<14 && strcmp(name,pad_names[i])) i++;
    return i;
}

static bool read_card_keys(const char *card) {
    char path[PATH_MAX], line[160];
    memset(&card_keys,0,sizeof card_keys);
    /* Old defaults and old cards sometimes exchanged the two screen labels. */
    m.bindings[PAD_SELECT]=1u<<NOKIA_LEFT_SOFT;
    m.bindings[PAD_START]=1u<<NOKIA_RIGHT_SOFT;
    const char *profile = getenv("NGVM_CARD_KEYS");
    int length = profile && *profile ? snprintf(path, sizeof path, "%s", profile)
                                     : snprintf(path, sizeof path, "%s.keys", card);
    if (length < 0 || (size_t)length >= sizeof path) return false;
    FILE *f=fopen(path,"r");
    if (!f) {
        card_keys.use_defaults = errno == ENOENT;
        return card_keys.use_defaults;
    }
    bool ok=true;
    while (fgets(line,sizeof line,f)) {
        char physical[24], guest[16], label[80];
        if (*line=='#' || *line=='\n' || *line=='\r') continue;
        if (sscanf(line,"%23s %15s %79[^\r\n]",physical,guest,label)!=3) {ok=false;break;}
        char *plus=strchr(physical,'+');
        const char *button=physical;
        unsigned modifier=14, key=0;
        if (plus) {
            *plus='\0';
            button=plus+1;
            modifier=pad_index(physical);
            if (modifier<10 || modifier>=14) {ok=false;break;}
            card_keys.chord_mask |= 1u<<modifier;
        }
        unsigned i=pad_index(button);
        while(key<sizeof cell_names/sizeof cell_names[0] && strcmp(guest,cell_names[key])) ++key;
        bool layer=!plus && i>=10 && i<14 && !strcmp(guest,"layer");
        if(i==14 || (plus && i==modifier) ||
           (!layer && key==sizeof cell_names/sizeof cell_names[0])) {ok=false;break;}
        if(!plus && (i==PAD_SELECT || i==PAD_START)) {
            unsigned soft=i==PAD_SELECT ? NOKIA_LEFT_SOFT : NOKIA_RIGHT_SOFT;
            if(key!=soft) {
                key=soft;
                snprintf(guest,sizeof guest,"%s",cell_names[soft]);
                snprintf(label,sizeof label,"%s soft key",i==PAD_SELECT?"Left":"Right");
            }
        }
        unsigned *seen=plus?&card_keys.shifted[modifier-10]:&card_keys.seen;
        if(*seen & (1u<<i)) {ok=false;break;}
        *seen |= 1u<<i;
        uint32_t value=layer?0:1u<<key;
        if (plus) card_keys.alternate[modifier-10][i]=value;
        else {
            m.bindings[i]=value;
            if(layer) card_keys.layer_mask |= 1u<<i;
            snprintf(card_keys.labels[i],sizeof card_keys.labels[i],"%.76s [%.15s]",label,guest);
        }
    }
    ok=ok && !ferror(f) && card_keys.seen==0x3fff && card_keys.chord_mask==card_keys.layer_mask;
    fclose(f);
    if (ok) {
        for(unsigned held=0;held<16;held++) {
            memcpy(card_keys.map[held],m.bindings,sizeof card_keys.map[held]);
            for(unsigned layer=0;layer<4;layer++) {
                if(!(held&(1u<<layer)))continue;
                for(unsigned i=0;i<14;i++)
                    if(card_keys.shifted[layer]&(1u<<i))
                        card_keys.map[held][i]=card_keys.alternate[layer][i];
            }
        }
    }
    fprintf(stderr,"NGVM card controls %s: %s\n",ok?"loaded":"invalid",path);
    return ok;
}
const char *machine_pad_label(unsigned i) {
    return i<14 && card_keys.labels[i][0]?card_keys.labels[i]:NULL;
}

/* R2 is both a key and a modifier. Emit a solo trigger tap on release so
 * the guest never gets # or * on the way into or out of a keypad chord. */
static uint32_t default_keypad(uint16_t *pad) {
    enum { UP = 4, L2 = 12, R2 = 13, NOKIA_ZERO = 12 };
    const uint16_t left = 1u << L2, right = 1u << R2;
    const uint16_t triggers = left | right, arrows = 15u << UP;
    uint16_t raw = *pad;
    uint16_t directions = raw & arrows;
    uint16_t previous = card_keys.previous_pad;
    uint16_t pressed = raw & ~previous;
    uint16_t taps = card_keys.pending_taps & ~raw;
    uint32_t keys = 0;
    if (taps & left) keys |= m.bindings[L2];
    if (taps & right) keys |= m.bindings[R2];
    card_keys.pending_taps = (card_keys.pending_taps & raw) | (pressed & triggers);

    /* A direction held through a modifier release must not become a fresh
     * arrow. A new R2 press can use that direction as a digit again. */
    card_keys.blocked_directions &= directions;
    if (pressed & right) card_keys.blocked_directions = 0;
    if ((previous & right) && !(raw & right))
        card_keys.blocked_directions |= previous & directions;

    if ((raw & triggers) == triggers) {
        keys |= 1u << NOKIA_ZERO;
        card_keys.pending_taps = 0;
        card_keys.blocked_directions |= directions;
    } else if ((raw & right) && directions) {
        static const unsigned digit[] = {2, 8, 4, 6}; /* up, down, left, right */
        uint16_t active = directions & ~card_keys.blocked_directions;
        for (unsigned i = 0; i < 4; i++)
            if (active & (1u << (UP + i))) keys |= 1u << (NOKIA_ZERO + digit[i]);
        card_keys.pending_taps &= ~right;
    }
    card_keys.previous_pad = raw;
    *pad = raw & ~(triggers | card_keys.blocked_directions | ((raw & right) ? arrows : 0));
    return keys;
}

uint32_t machine_pad_keys(uint16_t pad) {
    const uint32_t *map=card_keys.layer_mask ? card_keys.map[(pad>>10)&15] : m.bindings;
    uint32_t keys=card_keys.use_defaults ? default_keypad(&pad) : 0;
    for(unsigned i=0;i<14;i++) {
        unsigned bit=1u<<i;
        if(pad & bit) keys |= map[i];
    }
    return keys;
}
