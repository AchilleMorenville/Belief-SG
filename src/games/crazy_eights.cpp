#include "Belief-SG/games/crazy_eights.h"

#include <memory>
#include <vector>
#include <iostream>

#include "Belief-SG/core/action.h"
#include "Belief-SG/core/moves/move_piece.h"
#include "Belief-SG/core/moves/remove_piece_values.h"
#include "Belief-SG/core/moves/reveal.h"
#include "Belief-SG/core/moves/set_next_player.h"
#include "Belief-SG/core/moves/set_next_players.h"
#include "Belief-SG/core/moves/set_variable.h"
#include "Belief-SG/core/moves/remove_piece.h"
#include "Belief-SG/core/moves/shuffle.h"

#include "Belief-SG/core/piece_attribute.h"
#include "Belief-SG/core/piece_type.h"
#include "Belief-SG/core/piece_value.h"
#include "Belief-SG/core/player_id.h"
#include "Belief-SG/core/position.h"
#include "Belief-SG/core/state.h"
#include "Belief-SG/core/variable.h"
#include "Belief-SG/core/play_graph.h"

namespace belief_sg {

CrazyEights::CrazyEights(int num_players) : num_players_(num_players) {
    if (num_players_ < 2 || num_players_ > 7) {
        throw std::invalid_argument("Crazy Eights must be played with 2 to 7 players");
    }

    std::vector<std::vector<int>> adj(num_players_ + 2);
    play_graph_ = PlayGraph(adj);

    std::vector<PieceValue> card_values;
    for (int suit_id = 0; suit_id < 4; suit_id++) {
        for (int rank_id = 1; rank_id < 14; rank_id++) {
            card_values.push_back(PieceValue({{"suit", suit_id}, {"rank", rank_id}}));
        }
    }

    card_type_ = std::make_shared<const PieceType>(card_values);
}

std::string CrazyEights::name() const {
    return "Crazy Eights";
}

int CrazyEights::num_players() const {
    return num_players_;
}

const PlayGraph& CrazyEights::play_graph() const {
    return play_graph_;
}

State CrazyEights::initial_state(const PointOfView& point_of_view) const {
    StateBuilder state_builder(this->shared_from_this(), point_of_view);

    state_builder.set_initial_players({kChancePlayerId});

    for (int suit_id = 0; suit_id < 4; suit_id++) {
        for (int rank_id = 1; rank_id < 14; rank_id++) {
            state_builder.add_piece(card_type_, PieceValue({{"suit", suit_id}, {"rank", rank_id}}), {}, Position(num_players_+1));
        }
    }
    state_builder.add_variable(Variable("dealing", true));
    
    state_builder.add_variable(Variable("asked_suit", 0));
    state_builder.add_variable(Variable("last_player", kChancePlayerId));

    return state_builder.build();
}

std::vector<ProbAction> CrazyEights::legal_actions(const State& state, PlayerId player_id) const {
    if (std::ranges::find(state.current_players(), player_id) == state.current_players().end()) {
        std::cout << "The player can't play in this state\n";
        return {};
    }

    std::vector<ProbAction> actions;
    if (player_id == kChancePlayerId) {
        bool dealing = state.variable("dealing").value<bool>();
        if (dealing) {
            int num_cards_per_player = num_players_ == 2 ? 7 : 5;
            int remaining = state.get_pieces_at(Position(num_players_+1)).size();
            if (52 - num_players_ * num_cards_per_player == remaining) {  // All cards are dealt
                std::vector<std::unique_ptr<Move>> moves;
                moves.push_back(std::make_unique<MovePiece>(Position(num_players_+1), Position(num_players_)));
                moves.push_back(std::make_unique<Reveal>(Position(num_players_), all_players()));
                moves.push_back(std::make_unique<SetNextPlayer>(0));
                moves.push_back(std::make_unique<SetVariable>(Variable("dealing", false)));
                actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
            } else {  // Continue dealing
                int player_to = (52 - remaining) % num_players_;
                std::vector<std::unique_ptr<Move>> moves;
                moves.push_back(std::make_unique<MovePiece>(Position(num_players_+1), Position(player_to)));
                moves.push_back(std::make_unique<Reveal>(Position(player_to), std::vector<PlayerId>{player_to}));
                actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
            }
        } else {
            bool game_is_finished = false;
            for (int i = 0; i < num_players_; i++) {
                if (state.get_pieces_at(Position(i)).size() == 0) {
                    game_is_finished = true;
                    break;
                }
            }

            if (game_is_finished) {  // Should return cards one by one.
                int next_position_id = -1;
                int next_stack_id = -1;
                for (int p_id = 0; p_id < 4; p_id++) {
                    for (int stack_id = 0; stack_id < state.get_pieces_at(Position(p_id)).size(); stack_id++) {
                        Piece piece = state.get_piece_at(Position(p_id, stack_id));
                        if (all_players() != piece.observers) {
                            next_position_id = p_id;
                            next_stack_id = stack_id;
                        }
                    }
                }

                if (next_position_id == -1 || next_stack_id == -1) {
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<SetNextPlayers>(std::vector<PlayerId>{}));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                } else {
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<Reveal>(Position(next_position_id, next_stack_id), all_players()));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
            } else {  // Reshuffle the deck
                int num_cards = state.get_pieces_at(Position(num_players_)).size();
                if (num_cards-1 == 0) {  // There is no more cards to reshuffle, player pass
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<SetNextPlayer>((state.variable("last_player").value<int>() + 1) % num_cards));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                } else {
                    std::vector<std::unique_ptr<Move>> moves;
                    for (int stack_id = 0; stack_id < num_cards-1; stack_id++) {
                        moves.push_back(std::make_unique<MovePiece>(Position(num_players_, 0), Position(num_players_+1)));
                    }
                    moves.push_back(std::make_unique<Shuffle>(Position(num_players_+1)));
                    moves.push_back(std::make_unique<SetNextPlayer>(state.variable("last_player").value<int>()));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
            }

        }
    } else {  // PLayer can play
        PieceValue center_card = state.get_piece_at(Position(num_players_)).values[0];  // Should have only a single value since it is revealed to everyone.

        int center_suit = center_card.get_attribute("suit").value<int>();
        int center_rank = center_card.get_attribute("rank").value<int>();
        int asked_suit = state.variable("asked_suit").value<int>();

        std::vector<PieceValue> all_but_8;
        std::vector<PieceValue> all_8;
        for (int suit_id = 0; suit_id < 4; suit_id++) {
            for (int rank_id = 1; rank_id < 14; rank_id++) {
                if (rank_id != 8) {
                    all_but_8.push_back(PieceValue({{"suit", suit_id}, {"rank", rank_id}}));
                } else {
                    all_8.push_back(PieceValue({{"suit", suit_id}, {"rank", rank_id}}));
                }
            }
        }

        int remaining_hand = state.get_pieces_at(Position(player_id)).size();
        
        // Whatever the case, can play an 8.
        for (int stack_id = 0; stack_id < state.get_pieces_at(Position(player_id)).size(); stack_id++) {
            Piece piece = state.get_piece_at(Position(player_id, stack_id));
            if (piece.can_have(PieceAttribute("rank", 8))) {
                for (int next_asked_suit = 0; next_asked_suit < 4; next_asked_suit++) {
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id, stack_id), all_but_8));
                    moves.push_back(std::make_unique<Reveal>(Position(player_id, stack_id), all_players()));
                    moves.push_back(std::make_unique<MovePiece>(Position(player_id, stack_id), Position(num_players_)));
                    moves.push_back(std::make_unique<SetVariable>(Variable("asked_suit", next_asked_suit)));
                    moves.push_back(std::make_unique<SetVariable>(Variable("last_player", player_id)));
                    if (remaining_hand == 1) {
                        moves.push_back(std::make_unique<SetNextPlayer>(kChancePlayerId));
                    } else {
                        moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    }
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
            }
        }

        if (center_rank == 8) {  // Can follow asked suit but not play an 8
            std::vector<PieceValue> playable_piece_values;
            std::vector<PieceValue> unplayable_piece_values;
            for (int suit_id = 0; suit_id < 4; suit_id++) {
                for (int rank_id = 1; rank_id < 14; rank_id++) {
                    if (rank_id != 8 && suit_id != asked_suit) {
                        unplayable_piece_values.push_back(PieceValue({{"suit", suit_id}, {"rank", rank_id}}));
                    } else {
                        playable_piece_values.push_back(PieceValue({{"suit", suit_id}, {"rank", rank_id}}));
                    }
                }
            }
            
            for (int stack_id = 0; stack_id < state.get_pieces_at(Position(player_id)).size(); stack_id++) {
                Piece piece = state.get_piece_at(Position(player_id, stack_id));
                bool can_be_played = false;
                for (const auto& value : piece.values) {
                    int piece_rank = value.get_attribute("rank").value<int>();
                    int piece_suit = value.get_attribute("suit").value<int>();
                    if (piece_rank != 8 && piece_suit == asked_suit) {
                        can_be_played = true;
                        break;
                    }
                }
                if (can_be_played) {
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id, stack_id), unplayable_piece_values));
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id, stack_id), all_8));
                    moves.push_back(std::make_unique<Reveal>(Position(player_id, stack_id), all_players()));
                    moves.push_back(std::make_unique<MovePiece>(Position(player_id, stack_id), Position(num_players_)));
                    moves.push_back(std::make_unique<SetVariable>(Variable("last_player", player_id)));
                    if (remaining_hand == 1) {
                        moves.push_back(std::make_unique<SetNextPlayer>(kChancePlayerId));
                    } else {
                        moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    }
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
            }   
            bool assignment_possible = state.assignment_possible(Position(player_id), playable_piece_values);
            if (assignment_possible) {
                // Has to draw a card and all its cards are not from the playable category.
                if (state.get_pieces_at(Position(num_players_+1)).empty()) {
                    // No more cards to draw
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id), playable_piece_values));
                    moves.push_back(std::make_unique<SetVariable>(Variable("last_player", player_id)));
                    moves.push_back(std::make_unique<SetNextPlayer>(kChancePlayerId));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));  // TODO: Compute correct probability
                } else {
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id), playable_piece_values));
                    moves.push_back(std::make_unique<MovePiece>(Position(num_players_+1), Position(player_id)));
                    moves.push_back(std::make_unique<Reveal>(Position(player_id), std::vector<PlayerId>{player_id}));
                    moves.push_back(std::make_unique<SetVariable>(Variable("last_player", player_id)));
                    moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));  // TODO: Compute correct probability
                }
            }
        } else {  // Can follow rank or suit but not play an 8
            std::vector<PieceValue> playable_piece_values;
            std::vector<PieceValue> unplayable_piece_values;
            for (int suit_id = 0; suit_id < 4; suit_id++) {
                for (int rank_id = 1; rank_id < 14; rank_id++) {
                    if (rank_id != 8 && suit_id != center_suit && rank_id != center_rank) {
                        unplayable_piece_values.push_back(PieceValue({{"suit", suit_id}, {"rank", rank_id}}));
                    } else {
                        playable_piece_values.push_back(PieceValue({{"suit", suit_id}, {"rank", rank_id}}));
                    }
                }
            }
            
            for (int stack_id = 0; stack_id < state.get_pieces_at(Position(player_id)).size(); stack_id++) {
                Piece piece = state.get_piece_at(Position(player_id, stack_id));
                bool can_be_played = false;
                for (const auto& value : piece.values) {
                    int piece_rank = value.get_attribute("rank").value<int>();
                    int piece_suit = value.get_attribute("suit").value<int>();
                    if (piece_rank != 8 && (piece_suit == center_suit || piece_rank == center_rank)) {
                        can_be_played = true;
                        break;
                    }
                }
                if (can_be_played) {
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id, stack_id), unplayable_piece_values));
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id, stack_id), all_8));
                    moves.push_back(std::make_unique<Reveal>(Position(player_id, stack_id), all_players()));
                    moves.push_back(std::make_unique<MovePiece>(Position(player_id, stack_id), Position(num_players_)));
                    moves.push_back(std::make_unique<SetVariable>(Variable("last_player", player_id)));
                    if (remaining_hand == 1) {
                        moves.push_back(std::make_unique<SetNextPlayer>(kChancePlayerId));
                    } else {
                        moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    }
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));
                }
            }   
            bool assignment_possible = state.assignment_possible(Position(player_id), playable_piece_values);
            if (assignment_possible) {
                // Has to draw a card and all its cards are not from the playable category.
                if (state.get_pieces_at(Position(num_players_+1)).empty()) {
                    // No more cards to draw
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id), playable_piece_values));
                    moves.push_back(std::make_unique<SetVariable>(Variable("last_player", player_id)));
                    moves.push_back(std::make_unique<SetNextPlayer>(kChancePlayerId));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));  // TODO: Compute correct probability
                } else {
                    std::vector<std::unique_ptr<Move>> moves;
                    moves.push_back(std::make_unique<RemovePieceValues>(Position(player_id), playable_piece_values));
                    moves.push_back(std::make_unique<MovePiece>(Position(num_players_+1), Position(player_id)));
                    moves.push_back(std::make_unique<Reveal>(Position(player_id), std::vector<PlayerId>{player_id}));
                    moves.push_back(std::make_unique<SetVariable>(Variable("last_player", player_id)));
                    moves.push_back(std::make_unique<SetNextPlayer>((player_id + 1) % num_players_));
                    actions.push_back(ProbAction(Action(std::move(moves)), 1.0));  // TODO: Compute correct probability
                }
            }
        }




    }

    return actions;
}

bool CrazyEights::is_terminal(const State& state) const {
    return state.current_players().empty();
}

std::vector<double> CrazyEights::returns(const State& state) const {
    std::vector<double> scores(num_players_, 0.0);
    if (!is_terminal(state)) {
        return scores;
    }
    for (PlayerId player_id = 0; player_id < num_players_; player_id++) {
        int player_score = 0;
        for (const Piece& piece : state.get_pieces_at(Position(player_id))) {
            int piece_rank = piece.values[0].get_attribute("rank").value<int>();
            player_score -= value(piece_rank);
        }
        scores[player_id] = player_score;
    }
    return scores;
}

std::vector<PlayerId> CrazyEights::all_players() const {
    std::vector<PlayerId> players(num_players_);
    std::iota(players.begin(), players.end(), 0);
    return players;
}

int CrazyEights::value(int rank) const {
    if (rank == 8) {
        return 50;
    } else if (rank > 10) {
        return 10;
    } else {
        return rank;
    }
}
 
}  // namespace belief_sg
