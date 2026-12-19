#include "chess.hpp"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <stdexcept>

namespace ca {
namespace {
constexpr int KNIGHT_OFFSETS[8]={-33,-31,-18,-14,14,18,31,33};
constexpr int BISHOP_OFFSETS[4]={-17,-15,15,17};
constexpr int ROOK_OFFSETS[4]={-16,-1,1,16};
constexpr int KING_OFFSETS[8]={-17,-16,-15,-1,1,15,16,17};
bool onBoard(int s) { return s>=0 && s<128 && (s&0x88)==0; }
int sideOf(int8_t p) { return p>0?1:(p<0?-1:0); }
int kindOf(int8_t p) { return p<0?-p:p; }
int8_t makePiece(int side,int kind) { return static_cast<int8_t>(side*kind); }
int kingSquare(const Position& p,int side) {
    const int target=makePiece(side,KING);
    for(int s=0;s<128;++s) if(onBoard(s)&&p.board[s]==target) return s;
    return -1;
}
void addPawnMove(std::vector<Move>& out,int from,int to,int flags=0) {
    const int rank=to>>4;
    if(rank==0 || rank==7) {
        for(int promo:{QUEEN,ROOK,BISHOP,KNIGHT}) out.push_back({static_cast<uint8_t>(from),static_cast<uint8_t>(to),static_cast<uint8_t>(promo),static_cast<uint8_t>(flags)});
    } else out.push_back({static_cast<uint8_t>(from),static_cast<uint8_t>(to),0,static_cast<uint8_t>(flags)});
}
std::vector<Move> pseudoMoves(const Position& p) {
    std::vector<Move> out; out.reserve(64);
    for(int from=0;from<128;++from) {
        if(!onBoard(from)) { from+=7; continue; }
        const int8_t piece=p.board[from];
        if(sideOf(piece)!=p.side) continue;
        const int kind=kindOf(piece);
        if(kind==PAWN) {
            const int dir=-16*p.side;
            const int one=from+dir;
            if(onBoard(one)&&p.board[one]==EMPTY) {
                addPawnMove(out,from,one);
                const int startRank=p.side==1?6:1;
                const int two=one+dir;
                if((from>>4)==startRank&&onBoard(two)&&p.board[two]==EMPTY) out.push_back({static_cast<uint8_t>(from),static_cast<uint8_t>(two),0,NORMAL});
            }
            for(int df:{-1,1}) {
                const int to=one+df;
                if(!onBoard(to)) continue;
                if(sideOf(p.board[to])==-p.side) addPawnMove(out,from,to);
                else if(to==p.ep&&p.board[to]==EMPTY) addPawnMove(out,from,to,EN_PASSANT);
            }
            continue;
        }
        auto addIfValid=[&](int to) {
            if(!onBoard(to)||sideOf(p.board[to])==p.side||kindOf(p.board[to])==KING) return false;
            out.push_back({static_cast<uint8_t>(from),static_cast<uint8_t>(to),0,NORMAL});
            return p.board[to]==EMPTY;
        };
        if(kind==KNIGHT||kind==KING) {
            const int* offsets=kind==KNIGHT?KNIGHT_OFFSETS:KING_OFFSETS;
            const int count=kind==KNIGHT?8:8;
            for(int i=0;i<count;++i) addIfValid(from+offsets[i]);
        } else {
            const int* offsets=kind==BISHOP?BISHOP_OFFSETS:kind==ROOK?ROOK_OFFSETS:KING_OFFSETS;
            const int count=kind==QUEEN?8:4;
            for(int i=0;i<count;++i) {
                for(int to=from+offsets[i];onBoard(to);to+=offsets[i]) {
                    if(!addIfValid(to)) break;
                }
            }
        }
        if(kind==KING) {
            const int home=p.side==1?116:4;
            const uint8_t kingRight=p.side==1?1:4, queenRight=p.side==1?2:8;
            const int rook=p.side*ROOK;
            if(from==home&&!inCheck(p,p.side)) {
                if((p.castling&kingRight)&&p.board[home+3]==rook&&p.board[home+1]==EMPTY&&p.board[home+2]==EMPTY&&
                   !squareAttacked(p,home+1,-p.side)&&!squareAttacked(p,home+2,-p.side))
                    out.push_back({static_cast<uint8_t>(from),static_cast<uint8_t>(home+2),0,CASTLING});
                if((p.castling&queenRight)&&p.board[home-4]==rook&&p.board[home-1]==EMPTY&&p.board[home-2]==EMPTY&&p.board[home-3]==EMPTY&&
                   !squareAttacked(p,home-1,-p.side)&&!squareAttacked(p,home-2,-p.side))
                    out.push_back({static_cast<uint8_t>(from),static_cast<uint8_t>(home-2),0,CASTLING});
            }
        }
    }
    return out;
}
}

int squareFromName(const std::string& s) {
    if(s.size()!=2||s[0]<'a'||s[0]>'h'||s[1]<'1'||s[1]>'8') return -1;
    return (8-(s[1]-'0'))*16+(s[0]-'a');
}
std::string squareName(int sq) {
    if(!onBoard(sq)) return "?";
    std::string s="a1"; s[0]=static_cast<char>('a'+(sq&7)); s[1]=static_cast<char>('8'-(sq>>4)); return s;
}

bool parseFen(const std::string& fen,Position& out,std::string* error) {
    auto fail=[&](const std::string& e){if(error)*error=e;return false;};
    std::istringstream ss(fen); std::string board,turn,castle,ep; int half=0,full=1;
    if(!(ss>>board>>turn>>castle>>ep)) return fail("FEN must contain at least four fields");
    ss>>half>>full;
    Position p; p.board.fill(EMPTY);
    int rank=0,file=0;
    for(char c:board) {
        if(c=='/') { if(file!=8||rank>=7) return fail("Invalid FEN rank width"); ++rank; file=0; continue; }
        if(c>='1'&&c<='8') { file+=c-'0'; if(file>8)return fail("FEN rank overflow"); continue; }
        int kind=0; switch(std::tolower(static_cast<unsigned char>(c))) {
            case 'p':kind=PAWN;break;case 'n':kind=KNIGHT;break;case 'b':kind=BISHOP;break;case 'r':kind=ROOK;break;case 'q':kind=QUEEN;break;case 'k':kind=KING;break;default:return fail("Unknown piece in FEN");
        }
        if(file>=8) return fail("FEN rank overflow");
        p.board[rank*16+file++]=makePiece(std::isupper(static_cast<unsigned char>(c))?1:-1,kind);
    }
    if(rank!=7||file!=8) return fail("FEN must describe eight ranks of eight squares");
    if(turn!="w"&&turn!="b") return fail("Invalid FEN active color");
    p.side=turn=="w"?1:-1;
    p.castling=0;
    if(castle!="-") for(char c:castle) { uint8_t bit=0; switch(c){case 'K':bit=1;break;case 'Q':bit=2;break;case 'k':bit=4;break;case 'q':bit=8;break;default:return fail("Invalid castling rights");} if(p.castling&bit)return fail("Duplicate castling right");p.castling|=bit; }
    p.ep=static_cast<int16_t>(ep=="-"?-1:squareFromName(ep)); if(ep!="-"&&p.ep<0)return fail("Invalid en-passant square");
    if(half<0||full<1||half>65535||full>65535)return fail("Invalid FEN move counters");
    p.halfmove=static_cast<uint16_t>(half);p.fullmove=static_cast<uint16_t>(full);
    int whiteKings=0,blackKings=0;
    for(int s=0;s<128;++s)if(onBoard(s)){
        if(p.board[s]==KING)++whiteKings;
        if(p.board[s]==-KING)++blackKings;
        if(kindOf(p.board[s])==PAWN&&((s>>4)==0||(s>>4)==7))return fail("FEN cannot place an unpromoted pawn on the first or eighth rank");
    }
    if(whiteKings!=1||blackKings!=1)return fail("FEN must contain exactly one king per side");
    if((p.castling&1)&&(p.board[116]!=KING||p.board[119]!=ROOK))return fail("White kingside castling right has no king/rook on its home squares");
    if((p.castling&2)&&(p.board[116]!=KING||p.board[112]!=ROOK))return fail("White queenside castling right has no king/rook on its home squares");
    if((p.castling&4)&&(p.board[4]!=-KING||p.board[7]!=-ROOK))return fail("Black kingside castling right has no king/rook on its home squares");
    if((p.castling&8)&&(p.board[4]!=-KING||p.board[0]!=-ROOK))return fail("Black queenside castling right has no king/rook on its home squares");
    if(p.ep>=0){
        const int expectedRank=p.side==1?2:5;
        if((p.ep>>4)!=expectedRank||p.board[p.ep]!=EMPTY||p.board[p.ep+16*p.side]!=makePiece(-p.side,PAWN)||p.board[p.ep-16*p.side]!=EMPTY||p.halfmove!=0)
            return fail("Invalid en-passant target for the active side");
    }
    out=p; return true;
}

std::string toFen(const Position& p) {
    std::ostringstream o;
    for(int r=0;r<8;++r) { int empty=0; for(int f=0;f<8;++f) {int8_t pc=p.board[r*16+f];if(!pc){++empty;continue;}if(empty){o<<empty;empty=0;}char c=' ';switch(kindOf(pc)){case PAWN:c='p';break;case KNIGHT:c='n';break;case BISHOP:c='b';break;case ROOK:c='r';break;case QUEEN:c='q';break;case KING:c='k';break;}if(pc>0)c=static_cast<char>(std::toupper(c));o<<c;}if(empty)o<<empty;if(r!=7)o<<'/';}
    o<<(p.side==1?" w ":" b "); if(!p.castling)o<<'-';else {if(p.castling&1)o<<'K';if(p.castling&2)o<<'Q';if(p.castling&4)o<<'k';if(p.castling&8)o<<'q';}
    o<<' '<<(p.ep<0?"-":squareName(p.ep))<<' '<<p.halfmove<<' '<<p.fullmove;return o.str();
}

bool squareAttacked(const Position& p,int target,int bySide) {
    if(!onBoard(target))return false;
    // Reverse pawn lookup: a pawn attacking target is one rank behind its attack direction.
    const int pawnSource=target+16*bySide;
    for(int df:{-1,1}) {int s=pawnSource+df;if(onBoard(s)&&p.board[s]==makePiece(bySide,PAWN))return true;}
    for(int off:KNIGHT_OFFSETS){int s=target+off;if(onBoard(s)&&p.board[s]==makePiece(bySide,KNIGHT))return true;}
    for(int off:KING_OFFSETS){int s=target+off;if(onBoard(s)&&p.board[s]==makePiece(bySide,KING))return true;}
    for(int i=0;i<8;++i) {
        const int off=KING_OFFSETS[i]; const bool diagonal=(i==0||i==2||i==5||i==7);
        for(int s=target+off;onBoard(s);s+=off) {
            int8_t pc=p.board[s]; if(pc!=EMPTY) {if(sideOf(pc)==bySide) {int k=kindOf(pc);if(k==QUEEN||(diagonal&&k==BISHOP)||(!diagonal&&k==ROOK))return true;}break;}
        }
    }
    return false;
}
bool inCheck(const Position& p,int side) {int k=kingSquare(p,side);return k<0||squareAttacked(p,k,-side);}

Position applyMove(const Position& p,const Move& m) {
    Position n=p; const int8_t piece=n.board[m.from],captured=n.board[m.to];
    n.board[m.from]=EMPTY; n.board[m.to]=m.promotion?makePiece(p.side,m.promotion):piece;
    if(m.flags==EN_PASSANT)n.board[m.to+16*p.side]=EMPTY;
    if(m.flags==CASTLING) {int rf=m.to>m.from?m.from+3:m.from-4;int rt=m.to>m.from?m.from+1:m.from-1;n.board[rt]=n.board[rf];n.board[rf]=EMPTY;}
    if(kindOf(piece)==KING)n.castling&=p.side==1?static_cast<uint8_t>(~3):static_cast<uint8_t>(~12);
    if(kindOf(piece)==ROOK) {if(m.from==119)n.castling&=~1;if(m.from==112)n.castling&=~2;if(m.from==7)n.castling&=~4;if(m.from==0)n.castling&=~8;}
    if(kindOf(captured)==ROOK) {if(m.to==119)n.castling&=~1;if(m.to==112)n.castling&=~2;if(m.to==7)n.castling&=~4;if(m.to==0)n.castling&=~8;}
    n.ep=-1;if(kindOf(piece)==PAWN&&std::abs(static_cast<int>(m.to)-static_cast<int>(m.from))==32)n.ep=static_cast<int16_t>((static_cast<int>(m.from)+static_cast<int>(m.to))/2);
    n.halfmove=(kindOf(piece)==PAWN||captured!=EMPTY||m.flags==EN_PASSANT)?0:static_cast<uint16_t>(std::min<int>(65535,p.halfmove+1));
    if(p.side==-1)n.fullmove=static_cast<uint16_t>(std::min<int>(65535,p.fullmove+1));
    n.side=-p.side;return n;
}
std::vector<Move> legalMoves(const Position& p) {
    std::vector<Move> out; for(const Move& m:pseudoMoves(p)){Position n=applyMove(p,m);if(!inCheck(n,p.side))out.push_back(m);}return out;
}
bool parseUci(const std::string& text,const Position& p,Move& out) {
    if(text.size()!=4&&text.size()!=5)return false;
    int f=squareFromName(text.substr(0,2)),t=squareFromName(text.substr(2,2));
    if(f<0||t<0)return false;
    int promo=0;if(text.size()==5){switch(std::tolower(static_cast<unsigned char>(text[4]))){case 'n':promo=KNIGHT;break;case 'b':promo=BISHOP;break;case 'r':promo=ROOK;break;case 'q':promo=QUEEN;break;default:return false;}}
    for(const Move& m:legalMoves(p)) if(m.from==f&&m.to==t&&m.promotion==promo){out=m;return true;}
    return false;
}
std::string toUci(const Move& m) {std::string s=squareName(m.from)+squareName(m.to);if(m.promotion){char p='q';if(m.promotion==KNIGHT)p='n';if(m.promotion==BISHOP)p='b';if(m.promotion==ROOK)p='r';s+=p;}return s;}
int actionIndex(const Move& m){return (m.from/16*8+m.from%16)*64+(m.to/16*8+m.to%16);}

std::string san(const Position& p,const Move& m) {
    const int8_t pc=p.board[m.from];const bool capture=p.board[m.to]!=EMPTY||m.flags==EN_PASSANT;
    std::string s;if(m.flags==CASTLING)s=m.to>m.from?"O-O":"O-O-O";
    else {
        const int kind=kindOf(pc);const char symbols[]=" PNBRQK";
        if(kind!=PAWN){s+=symbols[kind];auto moves=legalMoves(p);bool sameFile=false,sameRank=false,ambiguous=false;for(const Move& x:moves)if(x.to==m.to&&x.from!=m.from&&kindOf(p.board[x.from])==kind){ambiguous=true;if((x.from&7)==(m.from&7))sameFile=true;if((x.from>>4)==(m.from>>4))sameRank=true;}if(ambiguous){if(!sameFile)s+=static_cast<char>('a'+(m.from&7));else if(!sameRank)s+=static_cast<char>('8'-(m.from>>4));else s+=squareName(m.from);}}
        else if(capture)s+=static_cast<char>('a'+(m.from&7));
        if(capture)s+='x';
        s+=squareName(m.to);
        if(m.promotion){s+='=';s+=symbols[m.promotion];}
    }
    Position next=applyMove(p,m);if(inCheck(next,next.side))s+=legalMoves(next).empty()?'#':'+';return s;
}
uint64_t perft(const Position& p,int depth){if(depth<=0)return 1;auto moves=legalMoves(p);if(depth==1)return moves.size();uint64_t n=0;for(auto&m:moves)n+=perft(applyMove(p,m),depth-1);return n;}
bool insufficientMaterial(const Position& p) {
    int nonKing=0,knights=0,bishops=0,bishopColor=-1;bool sameColor=true;
    for(int s=0;s<128;++s)if(onBoard(s)&&p.board[s]){int k=kindOf(p.board[s]);if(k==KING)continue;++nonKing;if(k==KNIGHT)++knights;else if(k==BISHOP){++bishops;int c=((s>>4)+(s&7))&1;if(bishopColor<0)bishopColor=c;else if(bishopColor!=c)sameColor=false;}else return false;}
    if(nonKing==0)return true;
    if(nonKing==1&&(knights==1||bishops==1))return true;
    return knights==0&&bishops==nonKing&&sameColor;
}
bool isDrawBy50Move(const Position& p){return p.halfmove>=100;}
bool isDrawBy75Move(const Position& p){return p.halfmove>=150;}
std::string gameStatus(const Position& p){auto m=legalMoves(p);if(m.empty())return inCheck(p,p.side)?"checkmate":"stalemate";if(insufficientMaterial(p)||isDrawBy75Move(p))return "draw";if(isDrawBy50Move(p))return "claimable_draw";return inCheck(p,p.side)?"check":"playing";}

} // namespace ca
