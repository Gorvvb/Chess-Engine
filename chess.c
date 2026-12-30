// Includes
#include <stdio.h>
#include <stdint.h>
#include <ctype.h>

// Defines
#define NO_SQUARE (-1)
#define NO_PROMOTION 0

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

// Enums
enum {
	// Castling rights, using one bit each
	WHITE_KINGSIDE  = 1,
	WHITE_QUEENSIDE = 2,
	BLACK_KINGSIDE  = 4,
	BLACK_QUEENSIDE = 8
};

enum {
	PAWN_WORTH   = 1,
	KNIGHT_WORTH = 3,
	BISHOP_WORTH = 3,
	ROOK_WORTH   = 5,
	QUEEN_WORTH  = 8, // 8 or 9
	KING_WORTH   = 20 // Probably change later
};

enum { WHITE, BLACK };
enum { PAWN, KNIGHT, BISHOP, ROOK, QUEEN, KING };

// Structs
typedef struct {
	uint64_t pieces[2][6];
	int sideToMove;
	int castlingRights;
	int enPassantSquare;
	int halfMoveCounter;
	int fullMoveCounter;
} Board;

typedef struct {
	int from;
	int to;
	int promotion;
} Move;

// Function definitions
void loadFEN(Board *board, const char *fen);

char pieceAt(const Board *board, int square);
uint64_t piecesOf(const Board *board, int color);
int hasPiece(const Board *board, int color, int type, int file, int rank);
int isSquareAttacked(const Board *board, int square, int by);
int leftKingInCheck(const Board *board);

void printBoard(const Board *board);

void makeMove(Board *board, int from, int to, int promotion);

void addPawnMove(Move *moves, int *count, int from, int to);
void generatePawnMoves(const Board *board, Move *moves, int *count);
void generateSlidingMoves(const Board *board, Move *moves, int *count);
void generateCastlingMoves(const Board *board, Move *moves, int *count);

void addMove(Move *moves, int *count, int from, int to, int promotion);
int generateMoves(const Board *board, Move *moves);
void printMove(Move move);

uint64_t perft(const Board *board, int depth);

//int evaluate(const Board *board);

// REMOVE THIS NOTE FROM "https://chessprogramming.org/Getting_Started -> UCI and Time Management":
// The simplest, and surprisingly effective, way to manage time is to cap the search time at remaining time/20 + increment/2, after which the search aborts.

void loadFEN(Board *board, const char *fen) {
	*board = (Board){0}; // Starts empty
	int rank = 7, file = 0; // FEN starts at a8

	while (*fen != '\0' && *fen != ' ') {
		char c = *fen;
		
		if (c == '/') {
			rank--;
			file = 0;
		} else if (isdigit(c)) {
			file += c - '0'; // '6' becomes 6
		} else {
			const char *letters = "pnbrqk";

			int color = BLACK;
			if (isupper(c)) {
				color = WHITE;
			}

			for (int type = PAWN; type <= KING; type++) {
				if (letters[type] == tolower(c)) {
					board->pieces[color][type] |= 1ULL << (rank * 8 + file);
				}
			}

			file++;
		}

		fen++;
	}

	fen++;

	// Checking which side should start to move.
	if (*fen == 'w') {
		board->sideToMove = WHITE;
	} else {
		board->sideToMove = BLACK;
	}

	fen += 2;

	while (*fen != '\0' && *fen != ' ') {
		if (*fen == 'K') board->castlingRights |= WHITE_KINGSIDE;
		if (*fen == 'Q') board->castlingRights |= WHITE_QUEENSIDE;
		if (*fen == 'k') board->castlingRights |= BLACK_KINGSIDE;
		if (*fen == 'q') board->castlingRights |= BLACK_QUEENSIDE;
		fen++;
	}

	fen++;
	
	if (*fen == '-') {
		board->enPassantSquare = NO_SQUARE;
		fen++;
	} else {
		board->enPassantSquare = (fen[1] - '1') * 8 + (fen[0] - 'a');
		fen += 2;
	}

	sscanf(fen, "%d %d", &board->halfMoveCounter, &board->fullMoveCounter);
}

char pieceAt(const Board *board, int square) {
    const char *letters[2] = { "PNBRQK", "pnbrqk" };
    uint64_t mask = 1ULL << square; // Only the bit for this square is set

    for (int color = WHITE; color <= BLACK; color++) {
        for (int type = PAWN; type <= KING; type++) {
            if (board->pieces[color][type] & mask) {
                return letters[color][type];
            }
        }
    }
    return '.';
}

uint64_t piecesOf(const Board *board, int color) {
	uint64_t all = 0;
	for (int type = PAWN; type <= KING; type++) {
		all |= board->pieces[color][type];
	}
	return all;
}

int hasPiece(const Board *board, int color, int type, int file, int rank) {
	if (file < 0 || file > 7 || rank < 0 || rank > 7) return 0;
	return (board->pieces[color][type] & (1ULL << (rank * 8 + file))) != 0;
}

int isSquareAttacked(const Board *board, int square, int by) {
	int file = square % 8;
	int rank = square / 8;
	uint64_t occupied = piecesOf(board, WHITE) | piecesOf(board, BLACK);

	const int knightSteps[8][2] = {
		{ 1,  2}, { 2,  1}, { 2, -1}, { 1, -2},
		{-1, -2}, {-2, -1}, {-2,  1}, {-1,  2}
	};
	
	// Four straight, then four diagonal
	const int directions[8][2] = {
		{1, 0}, {-1, 0}, {0, 1}, {0, -1},
		{1, 1}, {1, -1}, {-1, 1}, {-1, -1}
	};

	// Pawns: White attacks upwards, so look one rank below (and vice versa)
	int pawnRank = (by == WHITE) ? rank - 1 : rank + 1;
	if (hasPiece(board, by, PAWN, file - 1, pawnRank)) return 1;
	if (hasPiece(board, by, PAWN, file + 1, pawnRank)) return 1;

	for (int i = 0; i < 8; i++) {
		if (hasPiece(board, by, KNIGHT, file + knightSteps[i][0], rank + knightSteps[i][1])) return 1;
		if (hasPiece(board, by, KING, file + directions[i][0], rank + directions[i][1])) return 1;

		// Sliding pieces: walk outwards until something is in the way
		int slider = (i < 4) ? ROOK : BISHOP;
		int f = file + directions[i][0];
		int r = rank + directions[i][1];
		while (f >= 0 && f < 8 && r >= 0 && r < 8) {
			if (occupied & (1ULL << (r * 8 + f))) {
				if (hasPiece(board, by, slider, f, r)) return 1;
				if (hasPiece(board, by, QUEEN, f, r)) return 1;
				break;
			}
			f += directions[i][0];
			r += directions[i][1];
		}
	}
	return 0;
}

int leftKingInCheck(const Board *board) {
	int mover = !board->sideToMove;
	for (int square = 0; square < 64; square++) {
		if (board->pieces[mover][KING] & (1ULL << square)) {
			return isSquareAttacked(board, square, board->sideToMove);
		}
	}
	return 0;
}

void printBoard(const Board *board) {
    // Rank 8 is printed first, so White ends up at the bottom
    for (int rank = 7; rank >= 0; rank--) {
        printf("%d  ", rank + 1);
        for (int file = 0; file < 8; file++) { // a to h
            printf("%c ", pieceAt(board, rank * 8 + file));
        }
        printf("\n");
    }
    printf("\n   a b c d e f g h\n");
	printf("side: %d  castling: %d  enpassant square: %d  halfmoves: %d fullmoves: %d\n", board->sideToMove, board->castlingRights, board->enPassantSquare, board->halfMoveCounter, board->fullMoveCounter);
}

void makeMove(Board *board, int from, int to, int promotion) {
	uint64_t fromMask = 1ULL << from;
	uint64_t toMask   = 1ULL << to;
	int us = board->sideToMove;
	int them = !us;

	// Look at the current position, before we change it
	int isPawn = (board->pieces[us][PAWN] & fromMask) != 0;
	int isKing = (board->pieces[us][KING] & fromMask) != 0;
	int isCapture = 0;

	// Move piece, and remove any captured piece
    for (int type = PAWN; type <= KING; type++) {
		if (board->pieces[us][type] & fromMask) {
			board->pieces[us][type] &= ~fromMask;
			board->pieces[us][type] |= toMask;
		}
		if (board->pieces[them][type] & toMask) {
			board->pieces[them][type] &= ~toMask;
			isCapture = 1;
		}
	}

	// En passant
	if (isPawn && to == board->enPassantSquare) {
		int victim = (us == WHITE) ? to -8 : to + 8;
		board->pieces[them][PAWN] &= ~(1ULL << victim);
	}

	// Promotion
	if (promotion != NO_PROMOTION) {
		board->pieces[us][PAWN] &= ~toMask; // Remove pawn from mask
		board->pieces[us][promotion] |= toMask; // Place the promoted piece on the square
	}

	// Castling
	if (isKing && to == from + 2) {
		// Kingside
		board->pieces[us][ROOK] &= ~(1ULL << (from + 3));
		board->pieces[us][ROOK] |= (1ULL << (from + 1));
	} else if (isKing && to == from - 2) {
		// Queenside
		board->pieces[us][ROOK] &= ~(1ULL << (from - 4));
		board->pieces[us][ROOK] |= (1ULL << (from - 1));
	}

	// Removing castling rights when a king or rook moves home, or a rook is captured there.
	if (from == 4)  board->castlingRights &= ~(WHITE_KINGSIDE | WHITE_QUEENSIDE);
	if (from == 60) board->castlingRights &= ~(BLACK_KINGSIDE | BLACK_QUEENSIDE);
	if (from == 7  || to == 7)  board->castlingRights &= ~WHITE_KINGSIDE;
	if (from == 0  || to == 0)  board->castlingRights &= ~WHITE_QUEENSIDE;
	if (from == 63 || to == 63) board->castlingRights &= ~BLACK_KINGSIDE;
	if (from == 56 || to == 56) board->castlingRights &= ~BLACK_QUEENSIDE;

	// En passant only works if its right after a double pawn push
	board->enPassantSquare = NO_SQUARE;
	if (isPawn && (to == from + 16 || to == from - 16)) {
		board->enPassantSquare = (from + to) / 2;
	}

	// Counters and turn
	if (isPawn || isCapture) {
		board->halfMoveCounter = 0;
	} else {
		board->halfMoveCounter++;
	}
	if (us == BLACK) board->fullMoveCounter++;
	board->sideToMove = them;
}

void addPawnMove(Move *moves, int *count, int from, int to) {
	if (to / 8 == 0 || to / 8 == 7) {
		addMove(moves, count, from, to, QUEEN);
		addMove(moves, count, from, to, ROOK);
		addMove(moves, count, from, to, BISHOP);
		addMove(moves, count, from, to, KNIGHT);
	} else {
		addMove(moves, count, from, to, NO_PROMOTION);
	}
}

void generatePawnMoves(const Board *board, Move *moves, int *count) {
	int us = board->sideToMove;
	uint64_t enemies = piecesOf(board, !us);
	uint64_t occupied = enemies | piecesOf(board, us);

	int forward = (us == WHITE) ? 8 : -8;
	int startRank = (us == WHITE) ? 1 : 6; // 2 or 7, when counting from 0

	for (int from = 0; from < 64; from++) {
		if (!(board->pieces[us][PAWN] & (1ULL << from))) continue; // There is no pawn here

		// Can only push to an empty square
		int to = from + forward;
		if (!(occupied & (1ULL << to))) {
			addPawnMove(moves, count, from, to);

			int doubleUp = to + forward;
			if (from / 8 == startRank && !(occupied & (1ULL << doubleUp))) {
				addPawnMove(moves, count, from, doubleUp);
			}
		}

		// Capturing
		for (int side = -1; side <= 1;  side += 2) {
			int file = from % 8 + side;
			if (file < 0 || file > 7) continue; // Off the board

			int target = from + forward + side;
			if ((enemies & (1ULL << target)) || target == board->enPassantSquare) {
				addPawnMove(moves, count, from, target);
			}
		}
	}
}

void generateSlidingMoves(const Board *board, Move *moves, int *count) {
	int us = board->sideToMove;
	uint64_t ownPieces = piecesOf(board, us);
	uint64_t enemies = piecesOf(board, !us);

	// {file step, rank step}: four straight, then four diagonal
	const int directions[8][2] = {
		{1, 0}, {-1, 0}, {0, 1}, {0, -1},
		{1, 1}, {1, -1}, {-1, 1}, {-1, -1}
	};

	for (int from = 0; from < 64; from++) {
		uint64_t fromMask = 1ULL << from;
		int isBishop = (board->pieces[us][BISHOP] & fromMask) != 0;
		int isRook   = (board->pieces[us][ROOK] & fromMask) != 0;
		int isQueen  = (board->pieces[us][QUEEN] & fromMask) != 0;
		if (!isBishop && !isRook && !isQueen) continue;

		int first = isBishop ? 4 : 0; // Bishops skip the straight ones
		int last  = isRook ? 4 : 8;   // Rooks stop before the diagonals

		for (int i = first; i < last; i++) {
			int file = from % 8 + directions[i][0];
			int rank = from / 8 + directions[i][1];

			while (file >= 0 && file < 8 && rank >= 0 && rank < 8) {
				int to = rank * 8 + file;
				if (ownPieces & (1ULL << to)) break; // Blocked by our piece
				addMove(moves, count, from, to, NO_PROMOTION);
				if (enemies & (1ULL << to)) break;   // Capture, so stop here

				file += directions[i][0];
				rank += directions[i][1];
			}
		}
	}
}

void generateCastlingMoves(const Board *board, Move *moves, int *count) {
	int us = board->sideToMove;
	int them = !us;
	uint64_t occupied = piecesOf(board, WHITE) | piecesOf(board, BLACK);

	int king = (us == WHITE) ? 4 : 60; // e1 or e8
	int kingside  = (us == WHITE) ? WHITE_KINGSIDE  : BLACK_KINGSIDE;
	int queenside = (us == WHITE) ? WHITE_QUEENSIDE : BLACK_QUEENSIDE;

	// No castling out of check
	if (isSquareAttacked(board, king, them)) return;

	// Kingside: f and g must be empty and safe
	if ((board->castlingRights & kingside)
		&& !(occupied & ((1ULL << (king + 1)) | (1ULL << (king + 2))))
		&& !isSquareAttacked(board, king + 1, them)
		&& !isSquareAttacked(board, king + 2, them)) {
		addMove(moves, count, king, king + 2, NO_PROMOTION);
	}

	// Queenside: b, c and d must be empty, but only c and d must be safe
	if ((board->castlingRights & queenside)
		&& !(occupied & ((1ULL << (king - 1)) | (1ULL << (king - 2)) | (1ULL << (king - 3))))
		&& !isSquareAttacked(board, king - 1, them)
		&& !isSquareAttacked(board, king - 2, them)) {
		addMove(moves, count, king, king - 2, NO_PROMOTION);
	}
}

void addMove(Move *moves, int *count, int from, int to, int promotion) {
	moves[*count] = (Move){from, to, promotion};
	(*count)++;
}

int generateMoves(const Board *board, Move *moves) {
	int count = 0;
	int us = board->sideToMove;
	uint64_t ownPieces = piecesOf(board, us);

	// {file step, rank step}
	const int knightSteps[8][2] = {
		{ 1,  2}, { 2,  1}, { 2, -1}, { 1, -2},
		{-1, -2}, {-2, -1}, {-2,  1}, {-1,  2}
	};

	const int kingSteps[8][2] = {
		{1, 0}, {1, 1}, {1, -1},
		{0, 1}, {0, -1},
		{-1, 0}, {-1, 1}, {-1,-1}
	};

	for (int from = 0; from < 64; from++) {
		if (board->pieces[us][KNIGHT] & (1ULL << from)) {
			for (int i = 0; i < 8; i++) {
				int file = from % 8 + knightSteps[i][0];
				int rank = from / 8 + knightSteps[i][1];
				if (file < 0 || file > 7 || rank < 0 || rank > 7) continue; // Off the board

				int to = rank * 8 + file;
				if (ownPieces & (1ULL << to)) continue; // Our own piece is there

				addMove(moves, &count, from, to, NO_PROMOTION);
			}
		}
		if (board->pieces[us][KING] & (1ULL << from)) {
			for (int i = 0; i < 8; i++) {
				int file = from % 8 + kingSteps[i][0];
				int rank = from / 8 + kingSteps[i][1];
				if (file < 0 || file > 7 || rank < 0 || rank > 7) continue; // Off the board

				int to = rank * 8 + file;
				if (ownPieces & (1ULL << to)) continue; // Our own piece is there

				addMove(moves, &count, from, to, NO_PROMOTION);
			}
		}
	}

	generatePawnMoves(board, moves, &count);
	generateSlidingMoves(board, moves, &count);
	generateCastlingMoves(board, moves, &count);
	return count;
}

void printMove(Move move) {
	printf("%c%c%c%c\n", 'a' + move.from % 8, '1' + move.from / 8, 'a' + move.to % 8,   '1' + move.to / 8);
	if (move.promotion != NO_PROMOTION) printf("%c", "pnbrqk"[move.promotion]);
	printf("\n");
}

uint64_t perft(const Board *board, int depth) {
	if (depth == 0) return 1;

	Move moves[256];
	int count = generateMoves(board, moves);
	uint64_t nodes = 0;

	for (int i = 0; i < count; i++) {
		Board next = *board; // A copy, so there's nothing to undo
		makeMove(&next, moves[i].from, moves[i].to, moves[i].promotion);

		if (!leftKingInCheck(&next)) {
			nodes += perft(&next, depth - 1);
		}
	}
	return nodes;
}

int main(void) {
	Board board;
	loadFEN(&board, START_FEN);

	for (int depth = 1; depth <= 4; depth++) {
		printf("depth %d: %llu\n", depth, (unsigned long long)perft(&board, depth));
	}

	return 0;
}