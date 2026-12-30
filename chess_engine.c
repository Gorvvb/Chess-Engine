// Includes
#include <stdio.h>
#include <stdint.h>
#include <ctype.h>
#include <string.h>
#include <time.h>
#include <limits.h>

#include "raylib.h"

// Defines
#define WIDTH 800
#define HEIGHT 800
#define SQUARE (WIDTH / 8) // Maybe 8

#define NO_SQUARE (-1)
#define NO_PROMOTION 0

#define START_FEN "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1"

#define MATE_SCORE 100000
#define INFINITE_SCORE 1000000
#define MAX_DEPTH 64

// Clock for each side in self-play
#define START_TIME_MS 10000
#define INCREMENT_MS 100

#define TWO_PLAYERS (-1)

#define PIECE_FONT "C:/Windows/Fonts/seguisym.ttf"
#define PIECE_SIZE 90

// Enums
enum {
	// Castling rights, using one bit each
	WHITE_KINGSIDE  = 1,
	WHITE_QUEENSIDE = 2,
	BLACK_KINGSIDE  = 4,
	BLACK_QUEENSIDE = 8
};

// Using centipawns
const int PIECE_VALUE[6] = {100, 320, 330, 500, 900, 0};

int PIECE_GLYPHS[6] = {0x265F, 0x265E, 0x265D, 0x265C, 0x265B, 0x265A};

enum { cWHITE, cBLACK };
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

// Every position since the last capture or pawn move, oldest first
Board history[256];
int historyLength = 0;

// Used to stop the search when time runs out
long long searchDeadline;
long long nodesSearched;
int searchStopped;

// Function definitions
void loadFEN(Board *board, const char *fen);

char pieceAt(const Board *board, int square);
uint64_t piecesOf(const Board *board, int color);
int hasPiece(const Board *board, int color, int type, int file, int rank);
int isSquareAttacked(const Board *board, int square, int by);
int leftKingInCheck(const Board *board);
int inCheck(const Board *board);

void printBoard(const Board *board);
void printMove(Move move);

void makeMove(Board *board, int from, int to, int promotion);
void playMove(Board *board, Move move);

void addMove(Move *moves, int *count, int from, int to, int promotion);
void addPawnMove(Move *moves, int *count, int from, int to);
void generatePawnMoves(const Board *board, Move *moves, int *count);
void generateSlidingMoves(const Board *board, Move *moves, int *count);
void generateCastlingMoves(const Board *board, Move *moves, int *count);
int generateMoves(const Board *board, Move *moves);

uint64_t perft(const Board *board, int depth);

int usableEnPassant(const Board *board);
int samePosition(const Board *a, const Board *b);
int timesSeen(const Board *board);

int centerBonus(int square);
int evaluate(const Board *board);

void capturesFirst(const Board *board, Move *moves, int count);
int negamax(const Board *board, int depth, int ply, int alpha, int beta);
Move findBestMove(const Board *board, int depth, int *bestScore);

long long nowMs(void);
int timeIsUp(void);
Move think(const Board *board, long long remainingMs, long long incrementMs, int *bestScore, int *depthReached);

void drawPiece(Font font, char piece, int x, int y);

int legalMovesFrom(const Board *board, int from, Move *out);
const char *gameResult(const Board *board);

// Board setup and printing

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

			int color = cBLACK;
			if (isupper(c)) {
				color = cWHITE;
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
		board->sideToMove = cWHITE;
	} else {
		board->sideToMove = cBLACK;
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

	for (int color = cWHITE; color <= cBLACK; color++) {
		for (int type = PAWN; type <= KING; type++) {
			if (board->pieces[color][type] & mask) {
				return letters[color][type];
			}
		}
	}
	return '.';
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

// Prints "e2e4", or "a7a8q" for a promotion
void printMove(Move move) {
	printf("%c%c%c%c", 'a' + move.from % 8, '1' + move.from / 8, 'a' + move.to % 8, '1' + move.to / 8);
	if (move.promotion != NO_PROMOTION) printf("%c", "pnbrqk"[move.promotion]);
	printf("\n");
}

// Looking at the board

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
	uint64_t occupied = piecesOf(board, cWHITE) | piecesOf(board, cBLACK);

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
	int pawnRank = (by == cWHITE) ? rank - 1 : rank + 1;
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

// After makeMove: did the player who just moved leave their king attacked?
int leftKingInCheck(const Board *board) {
	int mover = !board->sideToMove;
	for (int square = 0; square < 64; square++) {
		if (board->pieces[mover][KING] & (1ULL << square)) {
			return isSquareAttacked(board, square, board->sideToMove);
		}
	}
	return 0;
}

// Is the side to move in check?
int inCheck(const Board *board) {
	Board flipped = *board;
	flipped.sideToMove = !board->sideToMove;
	return leftKingInCheck(&flipped);
}

// Making moves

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
		int victim = (us == cWHITE) ? to - 8 : to + 8;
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
	if (us == cBLACK) board->fullMoveCounter++;
	board->sideToMove = them;
}

// For real moves in a game. The search uses makeMove
void playMove(Board *board, Move move) {
	history[historyLength++] = *board;
	makeMove(board, move.from, move.to, move.promotion);
	if (board->halfMoveCounter == 0) historyLength = 0; // Nothing earlier can return
}

// Move generation

void addMove(Move *moves, int *count, int from, int to, int promotion) {
	moves[*count] = (Move){from, to, promotion};
	(*count)++;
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

	int forward = (us == cWHITE) ? 8 : -8;
	int startRank = (us == cWHITE) ? 1 : 6; // 2 or 7, when counting from 0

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
		for (int side = -1; side <= 1; side += 2) {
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
	uint64_t occupied = piecesOf(board, cWHITE) | piecesOf(board, cBLACK);

	int king = (us == cWHITE) ? 4 : 60; // e1 or e8
	int kingside  = (us == cWHITE) ? WHITE_KINGSIDE  : BLACK_KINGSIDE;
	int queenside = (us == cWHITE) ? WHITE_QUEENSIDE : BLACK_QUEENSIDE;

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

// Draw by repetition

// The en passant square only matters if a pawn can actually use it
int usableEnPassant(const Board *board) {
	int square = board->enPassantSquare;
	if (square == NO_SQUARE) return NO_SQUARE;

	int us = board->sideToMove;
	int file = square % 8;
	int rank = square / 8 + (us == cWHITE ? -1 : 1);

	if (hasPiece(board, us, PAWN, file - 1, rank)) return square;
	if (hasPiece(board, us, PAWN, file + 1, rank)) return square;
	return NO_SQUARE;
}

// The move counters don't matter here
int samePosition(const Board *a, const Board *b) {
	return a->sideToMove == b->sideToMove
		&& a->castlingRights == b->castlingRights
		&& memcmp(a->pieces, b->pieces, sizeof a->pieces) == 0
		&& usableEnPassant(a) == usableEnPassant(b);
}

// How many times this position has occurred before
int timesSeen(const Board *board) {
	int seen = 0;
	int oldest = historyLength - board->halfMoveCounter;

	for (int i = historyLength - 1; i >= 0 && i >= oldest; i--) {
		if (samePosition(board, &history[i])) seen++;
	}
	return seen;
}

// Evaluation and search

// 0 in the corners, up to 6 on the four center squares
int centerBonus(int square) {
	int file = square % 8;
	int rank = square / 8;
	int fileScore = (file < 4) ? file : 7 - file;
	int rankScore = (rank < 4) ? rank : 7 - rank;
	return fileScore + rankScore;
}

// Positive means the side to move is doing well
int evaluate(const Board *board) {
	int score = 0;

	// Count material
	for (int type = PAWN; type <= KING; type++) {
		int white = __builtin_popcountll(board->pieces[cWHITE][type]);
		int black = __builtin_popcountll(board->pieces[cBLACK][type]);
		score += PIECE_VALUE[type] * (white - black);
	}

	// Knights and bishops are better near the center
	for (int square = 0; square < 64; square++) {
		uint64_t mask = 1ULL << square;
		if ((board->pieces[cWHITE][KNIGHT] | board->pieces[cWHITE][BISHOP]) & mask) {
			score += 5 * centerBonus(square);
		}
		if ((board->pieces[cBLACK][KNIGHT] | board->pieces[cBLACK][BISHOP]) & mask) {
			score -= 5 * centerBonus(square);
		}
	}

	return (board->sideToMove == cWHITE) ? score : -score;
}

// Trying captures first means more branches get cut off
void capturesFirst(const Board *board, Move *moves, int count) {
	uint64_t enemies = piecesOf(board, !board->sideToMove);
	int front = 0;

	for (int i = 0; i < count; i++) {
		if (enemies & (1ULL << moves[i].to)) {
			Move temp = moves[front];
			moves[front++] = moves[i];
			moves[i] = temp;
		}
	}
}

// Time management

// Milliseconds. On Windows, clock() measures real time
long long nowMs(void) {
	return (long long)clock() * 1000 / CLOCKS_PER_SEC;
}

int timeIsUp(void) {
	// Reading the clock at every position would slow the search down
	nodesSearched++;
	if (nodesSearched % 2048 == 0 && nowMs() >= searchDeadline) searchStopped = 1;
	return searchStopped;
}

// Search

int negamax(const Board *board, int depth, int ply, int alpha, int beta) {
	if (timeIsUp()) return 0; // An unfinished search gets thrown away

	// In the search, one repeat is enough to call it a draw
	if (timesSeen(board) > 0) return 0;
	if (board->halfMoveCounter >= 100 && !inCheck(board)) return 0;
	if (depth == 0) return evaluate(board);

	Move moves[256];
	int count = generateMoves(board, moves);
	capturesFirst(board, moves, count);
	int legalMoves = 0;

	history[historyLength++] = *board; // Part of the line being searched

	for (int i = 0; i < count; i++) {
		Board next = *board;
		makeMove(&next, moves[i].from, moves[i].to, moves[i].promotion);
		if (leftKingInCheck(&next)) continue;
		legalMoves++;

		// The window flips, because we swap sides
		int score = -negamax(&next, depth - 1, ply + 1, -beta, -alpha);

		if (score >= beta) {
			alpha = beta;
			break; // Not return, so historyLength-- still runs
		}
		if (score > alpha) alpha = score;
	}

	historyLength--;

	if (legalMoves == 0) {
		return inCheck(board) ? -MATE_SCORE + ply : 0; // Mate or stalemate
	}
	return alpha;
}

// Returns a move with from == to if there are no legal moves
Move findBestMove(const Board *board, int depth, int *bestScore) {
	Move moves[256];
	int count = generateMoves(board, moves);
	capturesFirst(board, moves, count);
	Move bestMove = {0};
	int alpha = -INFINITE_SCORE;

	history[historyLength++] = *board;

	for (int i = 0; i < count; i++) {
		Board next = *board;
		makeMove(&next, moves[i].from, moves[i].to, moves[i].promotion);
		if (leftKingInCheck(&next)) continue;

		int score = -negamax(&next, depth - 1, 1, -INFINITE_SCORE, -alpha);
		if (score > alpha) {
			alpha = score;
			bestMove = moves[i];
		}
	}

	historyLength--;

	*bestScore = alpha;
	return bestMove;
}

// Searches deeper and deeper until the time for this move is used up
Move think(const Board *board, long long remainingMs, long long incrementMs, int *bestScore, int *depthReached) {
	// From chessprogramming.org: remaining time / 20 + increment / 2
	long long budget = remainingMs / 20 + incrementMs / 2;
	if (budget > remainingMs / 2) budget = remainingMs / 2; // Safety when nearly out
	long long deadline = nowMs() + budget;

	// Depth 1 is never interrupted, so there is always a move to play
	searchStopped = 0;
	searchDeadline = LLONG_MAX;
	Move best = findBestMove(board, 1, bestScore);
	*depthReached = 1;
	if (best.from == best.to) return best; // No legal moves

	searchDeadline = deadline;
	for (int depth = 2; depth <= MAX_DEPTH; depth++) {
		int score;
		Move move = findBestMove(board, depth, &score);
		if (searchStopped) break; // Keep the last finished depth

		best = move;
		*bestScore = score;
		*depthReached = depth;
		if (score > MATE_SCORE - MAX_DEPTH) break; // Found a forced mate
	}
	return best;
}

void drawPiece(Font font, char piece, int x, int y) {
	int type = (int)(strchr("pnbrqk", tolower(piece)) - "pnbrqk");
	int glyph = PIECE_GLYPHS[type];

	Color fill    = isupper(piece) ? RAYWHITE : BLACK;
	Color outline = isupper(piece) ? BLACK : RAYWHITE;

	// Center the visible shape in the square
	GlyphInfo info = GetGlyphInfo(font, glyph);
	Rectangle rec = GetGlyphAtlasRec(font, glyph);
	Vector2 pos = {
		x + (SQUARE - rec.width) / 2 - info.offsetX,
		y + (SQUARE - rec.height) / 2 - info.offsetY
	};

	// Outline: the same symbol, shifted a little in each direction
	for (int dx = -2; dx <= 2; dx += 2) {
		for (int dy = -2; dy <= 2; dy += 2) {
			DrawTextCodepoint(font, glyph, (Vector2){pos.x + dx, pos.y + dy}, PIECE_SIZE, outline);
		}
	}
	DrawTextCodepoint(font, glyph, pos, PIECE_SIZE, fill);
}

int legalMovesFrom(const Board *board, int from, Move *out) {
	Move moves[256];
	int count = generateMoves(board, moves);
	int n = 0;

	for (int i = 0; i < count; i++) {
		if (moves[i].from != from) continue;
		Board next = *board;
		makeMove(&next, moves[i].from, moves[i].to, moves[i].promotion);
		if (!leftKingInCheck(&next)) out[n++] = moves[i];
	}
	return n;
}

// Returns NULL while the game is still going
const char *gameResult(const Board *board) {
	int legal = 0;
	Move out[64];
	for (int square = 0; square < 64 && !legal; square++) {
		if (piecesOf(board, board->sideToMove) & (1ULL << square)) {
			legal = legalMovesFrom(board, square, out);
		}
	}

	if (!legal) {
		if (!inCheck(board)) return "Stalemate";
		return board->sideToMove == cWHITE ? "Checkmate, Black wins" : "Checkmate, White wins";
	}
	if (board->halfMoveCounter >= 100) return "Draw: 50-move rule";
	if (timesSeen(board) >= 2) return "Draw: threefold repetition";
	return NULL;
}

int main(void) {
	InitWindow(WIDTH, HEIGHT, "Chess engine");
	SetTargetFPS(60);
	Font pieceFont = LoadFontEx(PIECE_FONT, PIECE_SIZE, PIECE_GLYPHS, 6);

	Color light = {240, 217, 181, 255};
	Color dark  = {181, 136, 99, 255};

	Board board;
	loadFEN(&board, START_FEN);
	historyLength = 0;

	Move targets[64];
	int targetCount = 0;
	Move lastMove = {0}; // from == to means no move yet
	const char *result = NULL;
	long long engineClockMs = START_TIME_MS;

	int inMenu = 1;
	int human = cWHITE; // cWHITE, cBLACK or TWO_PLAYERS

	while (!WindowShouldClose())
	{
		int flipped = (human == cBLACK); // Your own pieces at the bottom

		// Input
		if (inMenu) {
			int choice = 0;
			if (IsKeyPressed(KEY_ONE)) { human = cWHITE; choice = 1; }
			if (IsKeyPressed(KEY_TWO)) { human = cBLACK; choice = 1; }
			if (IsKeyPressed(KEY_THREE)) { human = TWO_PLAYERS; choice = 1; }

			if (choice) {
				loadFEN(&board, START_FEN);
				historyLength = 0;
				targetCount = 0;
				lastMove = (Move){0};
				result = NULL;
				engineClockMs = START_TIME_MS;
				inMenu = 0;
			}
		} else if (IsKeyPressed(KEY_M)) {
			inMenu = 1;
		}

		int engineTurn = !inMenu && !result && human != TWO_PLAYERS && board.sideToMove != human;

		if (!inMenu && !result && !engineTurn && IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
			int col = GetMouseX() / SQUARE;
			int row = GetMouseY() / SQUARE;

			if (col >= 0 && col < 8 && row >= 0 && row < 8) {
				int square = flipped ? row * 8 + (7 - col) : (7 - row) * 8 + col;
				int moved = 0;

				for (int i = 0; i < targetCount; i++) {
					if (targets[i].to == square) {
						lastMove = targets[i]; // Queen comes first for promotions
						playMove(&board, lastMove);
						result = gameResult(&board);
						moved = 1;
						break;
					}
				}
				targetCount = moved ? 0 : legalMovesFrom(&board, square, targets);
			}
		}

		// The human may have just moved
		flipped = (human == cBLACK);
		engineTurn = !inMenu && !result && human != TWO_PLAYERS && board.sideToMove != human;

		// Drawing
		BeginDrawing();
		ClearBackground(RAYWHITE);

		for (int row = 0; row < 8; row++) {
			for (int col = 0; col < 8; col++) {
				int square = flipped ? row * 8 + (7 - col) : (7 - row) * 8 + col;
				int x = col * SQUARE, y = row * SQUARE;

				DrawRectangle(x, y, SQUARE, SQUARE, (row + col) % 2 == 0 ? light : dark);

				if (lastMove.from != lastMove.to && (square == lastMove.from || square == lastMove.to))
					DrawRectangle(x, y, SQUARE, SQUARE, Fade(BLUE, 0.3f));
				if (targetCount > 0 && square == targets[0].from)
					DrawRectangle(x, y, SQUARE, SQUARE, Fade(YELLOW, 0.5f));
				for (int i = 0; i < targetCount; i++) {
					if (targets[i].to == square) {
						DrawRectangle(x, y, SQUARE, SQUARE, Fade(GREEN, 0.4f));
						break;
					}
				}

				char piece = pieceAt(&board, square);
				if (piece != '.') drawPiece(pieceFont, piece, x, y);
			}
		}

		const char *message = NULL;
		if (inMenu) message = "1: Play White   2: Play Black   3: Two players";
		else if (result) message = TextFormat("%s  (M: menu)", result);
		else if (engineTurn) message = TextFormat("Thinking... (%.1f s left)", engineClockMs / 1000.0);

		if (message) {
			DrawRectangle(0, HEIGHT / 2 - 30, WIDTH, 60, Fade(BLACK, 0.75f));
			DrawText(message, (WIDTH - MeasureText(message, 30)) / 2, HEIGHT / 2 - 15, 30, WHITE);
		}

		EndDrawing();

		// Think only after the frame above is on screen
		if (engineTurn) {
			int score, depth;
			long long start = nowMs();
			Move best = think(&board, engineClockMs, INCREMENT_MS, &score, &depth);
			engineClockMs -= nowMs() - start;

			if (engineClockMs <= 0) {
				result = "Engine ran out of time, you win";
			} else {
				engineClockMs += INCREMENT_MS;
				lastMove = best;
				playMove(&board, lastMove);
				result = gameResult(&board);
			}
		}
	}

	UnloadFont(pieceFont);
	CloseWindow();
	return 0;
}